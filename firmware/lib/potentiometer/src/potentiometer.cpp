#include "potentiometer.h"
#include <Audio.h>



potentiometer::potentiometer(int pot_pin){
    this->pot_pin = pot_pin;
}  

void potentiometer::setup(int main_adress,float main_range,int alternate_adress,float alternate_range, int16_t *current_sysex_parameters_pointer,int alternate_initial_value,const std::function<void(int, int)> & apply_audio_parameter, int alternate_storage_adress){
    this->main_adress = main_adress;
    this->main_range = main_range;
    this->alternate_adress = alternate_adress;
    this->alternate_range=alternate_range;
    this->current_sysex_parameters_pointer=current_sysex_parameters_pointer;
    this->alternate_value=alternate_initial_value;
    this->apply_audio_parameter=apply_audio_parameter;
    this->alternate_storage_adress=alternate_storage_adress;
}  
void potentiometer::set_main(int adress){
    this->main_adress = adress;
}
void potentiometer::set_main_range(float range){
    this->main_range = range;
}
void potentiometer::set_alternate(int adress){
    this->alternate_adress = adress;
}
void potentiometer::set_alternate_range(float range){
    this->alternate_range = range;
}

void potentiometer::set_alternate_default(int alternate_initial_value){
    this->alternate_value=alternate_initial_value;
}


// Looks up the bounds declared for a parameter, as stored (floats in
// hundredths). Returns false for an address that declares none.
static const ParameterInfo* parameter_info(int adress){
    for(unsigned i=0;i<sizeof(parameter_lookup)/sizeof(parameter_lookup[0]);i++){
        if(parameter_lookup[i].sysex_adress==adress) return &parameter_lookup[i];
    }
    return nullptr;
}

// The bounds of a selector parameter. Returns false for everything else --
// floats, and integers with a wide continuous range such as times and
// frequencies -- which keep the existing proportional behaviour.
// generator/generate.py decides which parameters are selectors.
bool potentiometer::declared_bounds(int adress, int16_t &min_out, int16_t &max_out){
    const ParameterInfo* info=parameter_info(adress);
    if(!info || !info->is_selector) return false;
    min_out=info->min_value;
    max_out=info->max_value;
    return true;
}

// What the knob at this reading sets a parameter to. A selector runs across
// all its steps; anything else from its value less range percent to its value
// plus it, held within the parameter's own bounds, so a wide range doesn't send
// a value the parameter was never meant to take: the knob rests at the bound.
uint16_t potentiometer::sweep(int adress, float range, int reading, bool &discrete){
    int16_t d_min, d_max;
    discrete=declared_bounds(adress, d_min, d_max);
    uint16_t min_value = discrete ? d_min : max(0,current_sysex_parameters_pointer[adress]*(1.0-range/100.0));
    uint16_t max_value = discrete ? d_max : current_sysex_parameters_pointer[adress]*(1.0+range/100.0);
    int32_t output_value=constrain(map(reading, dead_zone, 1024-dead_zone, min_value, max_value), min_value, max_value);
    const ParameterInfo* info=parameter_info(adress);
    if(info) output_value=constrain(output_value, info->min_value, info->max_value);
    return output_value;
}

// Holds the current value until the reading has moved a fair way past the step
// boundary, so a control resting on a boundary does not flip on noise alone.
int16_t potentiometer::quantise(int16_t proposed, int16_t lo, int16_t hi, int adress){
    if(adress!=last_discrete_adress){
        last_discrete_adress=adress;
        last_discrete_output=proposed;
        last_discrete_reading=potentiometer_smoothed_value;
        return proposed;
    }
    if(proposed==last_discrete_output) return proposed;
    int16_t steps=hi-lo;
    if(steps<=0){
        last_discrete_output=proposed;
        last_discrete_reading=potentiometer_smoothed_value;
        return proposed;
    }
    float step_width=(float)(1024-2*dead_zone)/(float)(steps+1);
    if(abs(potentiometer_smoothed_value-last_discrete_reading) < step_width*0.6f){
        return last_discrete_output;
    }
    last_discrete_output=proposed;
    last_discrete_reading=potentiometer_smoothed_value;
    return proposed;
}

void potentiometer::force_update(){
    potentiometer_smoothed_value=0;
    potentiometer_old_value=1024;// bit of a hack to trigger an update of the main parameter
    update_parameter(false); //apply to the main the current value of the potentiometer.
    bool discrete;
    uint16_t output_value=sweep(alternate_adress, alternate_range, alternate_value, discrete);
    if(discrete){ last_discrete_adress=alternate_adress; last_discrete_output=output_value; last_discrete_reading=alternate_value; }
    apply_audio_parameter(alternate_adress, output_value); //now apply the value that was saved for the alternate. That allows to memorize the settings of the user.
    turned=-1; // a preset load, not a turn of the knob
    // nor the next moment: the smoothing, started from 0 above, stops short of the reading, and the loop's next
    // passes close the gap (on the device in 10-26 ms), each step past the threshold applied as if turned. A
    // turn that goes on past the moment counts.
    settling=settle_passes;
    rest=-1;
}

// A move is reported as a turn (take_turned) once the knob is turn_min from where it rested: where it was
// before a move that came after rest_ms without one. Less is a brush or a nudge (a hand brushing past turned
// a knob 2-4%, measured), though the setting follows it all the same.
FLASHMEM void potentiometer::note_turn(int adress){
    const uint32_t now=millis();
    if(rest<0 || now-moved_at>rest_ms) rest=potentiometer_old_value;
    moved_at=now;
    if(abs(potentiometer_smoothed_value-rest)>=turn_min){
        turned=adress;
        rest=potentiometer_smoothed_value;
    }
}

// The knob read from another pin (upside down swaps the chord and mod knobs' pins): the reading jumps to the
// other knob's, which is no turn either
FLASHMEM void potentiometer::set_pin(int pin){
    if(pin==pot_pin) return;
    pot_pin=pin;
    settling=settle_passes;
    rest=-1;
}

void potentiometer::pickup_on_next_switch(){
    pickup_next=true;
}

bool potentiometer::update_parameter(bool alternate_flag){
    uint16_t current_reading = 1024-analogRead(pot_pin);
    potentiometer_smoothed_value=(10*potentiometer_smoothed_value+current_reading)/11;
    if(settling) settling--;
    // Switching between main and alternate: after a switch that asked for pickup, the newly active
    // function keeps its value until the knob comes back to the position it was last set from.
    if(alternate_flag!=last_alternate){
        last_alternate=alternate_flag;
        int held=alternate_flag ? alternate_value : main_position;
        waiting = pickup_next && held>=0;
        if(waiting) waiting_side = potentiometer_smoothed_value>held ? 1 : -1;
        pickup_next=false;
        potentiometer_old_value=potentiometer_smoothed_value;   // the switch itself isn't a turn of the knob
    }
    if(waiting){
        int held=last_alternate ? alternate_value : main_position;
        int8_t side = potentiometer_smoothed_value>held ? 1 : -1;
        if(abs(potentiometer_smoothed_value-held)<=threshold || side!=waiting_side){
            waiting=false;                                      // reached (or crossed) it: the knob takes over from here
            potentiometer_old_value=potentiometer_smoothed_value;
        }
        return false;
    }
    //let's see if one of the register was modified in the meantime, that would justify a change 
    //it's a bit verbose, but the issue is that we want to allow the interface to modify the parameter, while taking into account the pot position 
    bool trigger_change=false;
    //here we want to make sure that primary values are always the one selected 
    if(!alternate_flag){
        if(current_sysex_parameters_pointer[main_adress]!=old_main_adress_value){
            trigger_change=true;
            old_main_adress_value=current_sysex_parameters_pointer[main_adress];
        }
    }

    if(abs(potentiometer_old_value-potentiometer_smoothed_value)>threshold || trigger_change){
        if(!trigger_change && !settling) note_turn(alternate_flag ? alternate_adress : main_adress);
        trigger_change=false;
        this->potentiometer_old_value=potentiometer_smoothed_value;
        if(!alternate_flag ){
            bool discrete;
            uint16_t output_value=sweep(main_adress, main_range, potentiometer_smoothed_value, discrete);
            int16_t d_min, d_max;
            if(discrete && declared_bounds(main_adress, d_min, d_max)) output_value=quantise(output_value, d_min, d_max, main_adress);
            Serial.println(output_value);
            apply_audio_parameter(main_adress, output_value); //note: applied but not saved. So we can still read the initial value 
            main_position=potentiometer_smoothed_value;     // where the main function was last set from, for pickup
            update_parameter(false); //loop again for the smoothing
        }else{
            bool discrete;
            uint16_t output_value=sweep(alternate_adress, alternate_range, potentiometer_smoothed_value, discrete);
            int16_t d_min, d_max;
            if(discrete && declared_bounds(alternate_adress, d_min, d_max)) output_value=quantise(output_value, d_min, d_max, alternate_adress);
            apply_audio_parameter(alternate_adress, output_value);
            this->alternate_value=potentiometer_smoothed_value;
            current_sysex_parameters_pointer[alternate_storage_adress] = potentiometer_smoothed_value; // saving the position in order to be able to retrieve it later
            return true;
        }
        
    }
    return false;
}
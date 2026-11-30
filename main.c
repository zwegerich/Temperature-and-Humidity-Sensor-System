

/**
 * main.c
 */


#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "launchpad.h"
#include "seg7.h"
#include "sensor.h"
#include "buzzer.h"


/*
 * The data structure for the entire system state
 */
typedef struct {
    // Alert state: If the system is alerted or not
    bool alerted;

    // Sound state: If the buzzer is on or off
    bool buzzer_on;

    // New data ready: true or false
    bool dataReady;

    // Display mode state: If system displays temperature or humidity
    enum {Temperature, Humidity} display_mode;

} SysState;


/*
 * The starting system state
 */
static SysState sys =
{
    false,         // not alerted
    false,         // buzzer not turned on
    false,         // data not ready yet
    {Temperature} // temperature display mode is default
};


/*
 * State struct for seven segment display
 */
Seg7Display seg7;


/*
 * The events
 */
Event trigger_sensor_reading_event;
Event sensor_read_event;
Event push_button_event;
Event buzzer_play_event;


/*
 * Trigger the sensor reading every 2 seconds
 * Max sampling rate is 1Hz (once per second)
 */
void TriggerSensorReading(Event *event)
{
    SensorTriggerReading();
    int delay = 2000;
    EventScheduleAfter(event, delay);
}


/*
 * Convert the humidity data
 */
float GetHumidity()
{
     int humidityInteger = ConvertBits(sensor.dataBits, 0, 8);   // Bits 0-7: integer part of humidity
     int humidityDecimal = ConvertBits(sensor.dataBits, 8, 8);   // Bits 8-15: decimal part of humidity (always 0 on DHT11)

     float humidity = humidityInteger + (humidityDecimal/10.0);  // Convert to a xx.xx form

     return humidity;
}


/*
 * Convert the temperature data
 */
float GetTemperature()
{
    int tempInteger = ConvertBits(sensor.dataBits, 16, 8);      // Bits 16-23: integer part of temperature
    int tempDecimal = ConvertBits(sensor.dataBits, 24, 8);      // Bits 24-31: decimal part of temperature

    float temp = tempInteger + (tempDecimal/10.0f);             // Convert to a xx.xx form

    return temp;

}


/*
 * Check push button activation
 * Push button controls display mode: temperature or humidity
 */
void CheckPushButton(Event *event)
{
    int button = PushButtonRead();       // Read the pressed button

    if(button == 1){
        sys.display_mode = Temperature;  // SW1: display temperature
    }
    else if (button == 2){
        sys.display_mode = Humidity;     // SW2: display humidity
    }
}


/*
 * Check the sensor input. If the data is outside normal range, put the system
 * in the alerted state. Otherwise, put it in the non-alerted state. Print messages and turn on LED
 */
void CheckSensor()
{
    float temp = GetTemperature();
    float humidity = GetHumidity();
    bool badTemp = 0;
    bool badHumidity = 0;

    if (temp < 21 || temp > 25) {            // temperature out of range
        badTemp = 1;
        uprintf("Alert: Temperature out of range\n\r");
    }

    if (humidity < 10 || humidity > 35) {    // humidity out of range
        badHumidity = 1;
        uprintf("Alert: Humidity out of range\n\r");
    }

    if (badTemp || badHumidity) {            // either one is bad
        sys.alerted = 1;
        LedTurnOnOff(true, false, false);
    }
    else {                                   // both within range
        sys.alerted = 0;
        LedTurnOnOff(false, false, false);
    }
}




/*
 * Display the temperature and humidity data in terminal and seven segment display
 */
void SensorDataPrint(Event *event)
{
    // Call functions to get the temperature and humidity floats (for terminal printing)
    double humidity = GetHumidity();
    double temp = GetTemperature();

    // Convert the floats to integer numbers so modulo can be used (for seven segment display)
    int humidityInt = humidity;     // Do not need the decimals when converting to integer for humidity (decimal part is always 0)
    int tempInt = (int)round(temp * 100);       // DO need decimal values for temperature; convert 45.56 --> 4556, etc.

    sys.dataReady = SensorDataReady();

    if(sys.dataReady == 1)                       // If data has been collected, check for out of range values and display data
    {
        CheckSensor();

        if (sys.display_mode == Temperature) {   // Check if temperature mode is selected

          //Display the temperature
          seg7.digit[0] = tempInt % 10;          // Display hundreths digit
          seg7.digit[1] = (tempInt/10) % 10;     // Display tenths digit
          seg7.digit[2] = (tempInt/100) % 10;    // Display ones digit
          seg7.digit[3] = (tempInt/1000) % 10;   // Display tens digit

          seg7.colon_on = true;                  // Turn on the colon to represent decimal
          Seg7Update(&seg7);                     // Update the 7-segment display

          }
        else {
          // Display the humidity humidity (no decimal)
          seg7.digit[0] = humidityInt % 10;      // Display hundreths digit
          seg7.digit[1] = (humidityInt/10) % 10; // Display tenths digit


          seg7.digit[2] = 10;        // Blank
          seg7.digit[3] = 10;        // Blank

          seg7.colon_on = false;     // Turn off the colon
          Seg7Update(&seg7);         // Update the 7-seg display


    }
        // Print the temperature and humidity in the terminal
        uprintf("Temperature: %.2lf °C   Humidity: %d%%\n\r\n", temp, humidityInt);
    }

    else // If data is not ready yet
    {
        uprintf("Gathering data\n\r");
    }

}




/*
 * Make buzzer beep when the system becomes alerted
 */
void BuzzerPlay(Event *event)
{
    uint32_t delay = 500;  // default checking interval


    if (sys.alerted){      // system alerted (determined from CheckSensor())
        // Turn buzzer on and off
        if (sys.buzzer_on){
            // The buzzer is on: turn it off
            BuzzerOff();
            sys.buzzer_on = false;
            delay = 500;                     // off for 500 ms
           }
        else {
            // The buzzer is off: turn it on
            BuzzerOn();
            sys.buzzer_on = true;
            delay = 5;                       // on for 5 ms
        }
      }
    else {
        // Make sure the buzzer is turned off
        if (sys.buzzer_on) {
            BuzzerOff();
            sys.buzzer_on = false;
          }
       }

    // schedule callback to buzzer play
    EventScheduleAfter(event, delay);
}



/*******************************************
 * The main function
 ******************************************/
void main(void)
{
    // Initialize the LaunchPad and peripherals
    LaunchPadInit();
    SensorInit();
    Seg7Init();
    BuzzerInit();

    // Initialize the events
    EventInit(&trigger_sensor_reading_event, TriggerSensorReading);
    EventInit(&sensor_read_event, SensorDataPrint);
    EventInit(&push_button_event, CheckPushButton);
    EventInit(&buzzer_play_event, BuzzerPlay);

    // Register events
    SensorEventRegister(&sensor_read_event);
    PushButtonEventRegister(&push_button_event);

    // Schedule time events
    EventSchedule(&trigger_sensor_reading_event, 100);
    EventSchedule(&buzzer_play_event, 100);

    while (true)
    {
        // Process any pending events
        EventProcess();

        // Wait for new events; CPU will sleep
        EventWait();
    }
}


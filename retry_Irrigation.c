#include <stdbool.h>
#include <stdio.h>
#include <lcd1602_i2c.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/mutex.h"

#define NUM_OF_SPRINKLERS 3
#define SOIL_MOISTURE_SENSOR_0 0
#define SOIL_MOISTURE_SENSOR_1 1
#define SOIL_MOISTURE_SENSOR_2 2
#define SENSE_WAIT_PERIOD_S 35

#define PIR_SENSOR 14
#define INTRUDER_ALERT 15

#define WATERING_DONE 0
#define NOT_WATERING -1

#define SPRINKLER_0 19
#define SPRINKLER_1 20
#define SPRINKLER_2 21

// sensing arrays
int waitBeforeNextSensing_s[NUM_OF_SPRINKLERS] = {0, 0, 0};
bool turnOn[NUM_OF_SPRINKLERS] = {false, false, false};


// sensing & watering arrays
bool isOn[NUM_OF_SPRINKLERS] = {false, false, false};
int wateringPeriodRemaining_s[NUM_OF_SPRINKLERS] = {true, true, true}; // needs locking

//core1 arrays
int core1WateringTimeRemaining[NUM_OF_SPRINKLERS] = {0, 0, 0};
bool isOff[NUM_OF_SPRINKLERS] = {true, true, true};

//core 1 initializer
auto_init_mutex(dataLocker);

void initializePin(int pinNumber, int direction, int toggleDuration);
void senseSoil();
bool getSoilCondition(int sensor);
void manageSprinklers();
void switchOnSprinkler(int sprinklerIndex);
void senseIntruder();
void togglePin(uint8_t pin, int toggleCount, int ms_period);
void updateIsOff(int sprinklerIndex);
void manageIrrigation();

int main()
{
    initializePin(PICO_DEFAULT_LED_PIN, GPIO_OUT, 0);

    // soil moisture sensors initialization
    initializePin(SOIL_MOISTURE_SENSOR_0, GPIO_IN, 0);
    initializePin(SOIL_MOISTURE_SENSOR_1, GPIO_IN, 0);
    initializePin(SOIL_MOISTURE_SENSOR_2, GPIO_IN, 0);

    // sprinklers initialization
    initializePin(SPRINKLER_0, GPIO_OUT, 0);
    initializePin(SPRINKLER_1, GPIO_OUT, 0);
    initializePin(SPRINKLER_2, GPIO_OUT, 0);

    //Intruder detection system initialization
    initializePin(PIR_SENSOR, GPIO_IN, 0);
    initializePin(INTRUDER_ALERT, GPIO_OUT, 0);

    while (true)
    {
        senseSoil(); 
        manageSprinklers();

        togglePin(PICO_DEFAULT_LED_PIN, 4, 250);
    }
}

/// @brief prepares a pin for operation as an input / output pin
/// @param pinNumber The number of the pin that must be initialize
/// @param direction The state into which the pin must be initialized
/// @param toggleDuration The duration for which the onboard LED must wait between on & off states as a sign of successful initialization.
void initializePin(int pinNumber, int direction, int toggleDuration)
{
    if (direction == GPIO_OUT)
    {
        gpio_init(pinNumber);
        gpio_set_dir(pinNumber, direction);

        togglePin(PICO_DEFAULT_LED_PIN, 2, toggleDuration);
    }

    else if (direction == GPIO_IN)
    {
        gpio_init(pinNumber);
        gpio_set_dir(pinNumber, direction);

        togglePin(PICO_DEFAULT_LED_PIN, 2, toggleDuration);
    }
}

/// @brief Checks the soil moisture of all areas where sprinklers are not active.
void senseSoil()
{
    bool soilDry = false;

    for (int thisMoistureSensor = 0; thisMoistureSensor < NUM_OF_SPRINKLERS; thisMoistureSensor++)
    {
        int theCorrespondingSprinkler = thisMoistureSensor;

        if (((bool)waitBeforeNextSensing_s[thisMoistureSensor]))
        {
            --waitBeforeNextSensing_s[thisMoistureSensor]; // the passing of the actual wait time is expected to be handled in the main loop.
            senseIntruder();
            continue;
        }

        soilDry = getSoilCondition(thisMoistureSensor);

        if (soilDry)
        {
            turnOn[theCorrespondingSprinkler] = true;
        }

        soilDry = false;
    }
}

/// @brief Handles reaction to sensor data by switching on sprinklers if needed.
void manageSprinklers()
{
    for (int thisSprinkler = 0; thisSprinkler < NUM_OF_SPRINKLERS; thisSprinkler++)
    {
        int correspondingSoilSensor = thisSprinkler;

        if (turnOn[thisSprinkler])
        {
            switchOnSprinkler(thisSprinkler);                                       // switches on, turn turnOn to false & isOn to true;
            waitBeforeNextSensing_s[correspondingSoilSensor] = SENSE_WAIT_PERIOD_S; // actual wait time implemented in the main while loop
        }
    }
}

/// @brief Obtains a boolean indicating whether or not the soil is dry
/// @param sensor The sensor used to get the soil condition.
/// @return true if the soil is dry and false if the soil is not dry.
bool getSoilCondition(int sensor)
{

    bool soilDry = false;

    switch (sensor)
    {
    case 0:
    {
        soilDry = (bool)gpio_get(SOIL_MOISTURE_SENSOR_0);
        break;
    }

    case 1:
    {
        soilDry = (bool)gpio_get(SOIL_MOISTURE_SENSOR_1);
        break;
    }

    case 2:
    {
        soilDry = (bool)gpio_get(SOIL_MOISTURE_SENSOR_2);
        break;
    }

    default:
    {
        togglePin(PICO_DEFAULT_LED_PIN, 7, 100);
        break;
    }
    }

    return soilDry;
}

/// @brief Checks whether or not an intruder has been detected and switches on the intruder alert as necessary.
void senseIntruder()
{
    bool intruderFound = gpio_get(PIR_SENSOR);

    if (intruderFound) {
        gpio_put(INTRUDER_ALERT, 1);
    }

    else {
        gpio_put(INTRUDER_ALERT, 0);
    }
}

/// @brief Turns a sprinkler on and updates the arrays of the program as necessary.
/// @param sprinklerIndex the pin that controls the aforementioned sprinkler.
void switchOnSprinkler(int sprinklerIndex)
{
    turnOn[sprinklerIndex] = false; //Needs to be done first otherwise offsetting might cause out of range indexing.
    updateIsOff(sprinklerIndex);

    sprinklerIndex += SPRINKLER_0; //used to correctly offset sprinklers.
    gpio_put(sprinklerIndex, GPIO_OUT);
}

/// @brief turns a gpio pin on and off a specified amount of times.
/// @param pin The pin that must be toggled.
/// @param toggleCount The number of times the pin must be toggled.
/// @param ms_period The duration between on & off states.
void togglePin(uint8_t pin, int toggleCount, int ms_period)
{
    if (ms_period <= 0)
        return;

    for (int counter = 0; counter < toggleCount; counter++)
    {
        gpio_put(pin, 1);
        sleep_ms(ms_period);

        gpio_put(pin, 0);
        sleep_ms(ms_period);
    }
}

void manageIrrigation() {


    while (true) {
        mutex_enter_blocking(&dataLocker);
        
        for (int thisSprinkler = 0; thisSprinkler < NUM_OF_SPRINKLERS; thisSprinkler++) { 
            if (isOff[thisSprinkler]) {
                continue;
            }

            else if (!((bool) core1WateringTimeRemaining[thisSprinkler])) {//when watering time reaches 0 the sprinkler is turned off
                isOff[thisSprinkler] = true;
                gpio_put(thisSprinkler, 0);
            }

            else {  
            --core1WateringTimeRemaining[thisSprinkler];
            }
        }

        //insertLCD stuff.

        mutex_exit(&dataLocker);
        sleep_ms(1000); //This is what actually ensures 30 seconds pass
    }
}

/// @brief Changes the state of the appropriate isOff[] element and launches the core in the process if necessary.
/// @param sprinklerIndex The index, in the various program arrays, of the sprinkler in question.
void updateIsOff(int sprinklerIndex) {
    bool core1NotRunning = true;

    mutex_enter_blocking(&dataLocker); //isOff is an intercore array that will be used here
    
    for (int thisSprinkler = 0; thisSprinkler < NUM_OF_SPRINKLERS; thisSprinkler++) { //Checks whether or not core1 is active.
        
        if (!isOff[thisSprinkler]) { //all elements of isOff are true when the core is not running at all, otherwise the core is running.
            core1NotRunning = false;
            break;
        }

        else {
            continue;
        }
    }

    core1WateringTimeRemaining[sprinklerIndex] = 30;
    isOff[sprinklerIndex] = false;

    if (core1NotRunning)
        multicore_launch_core1(manageIrrigation);

    mutex_exit(&dataLocker);
}
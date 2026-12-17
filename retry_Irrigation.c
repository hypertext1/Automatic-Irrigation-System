#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include "lcd1602_i2c.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/pwm.h"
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

//server Motor
#define SERVO_PIN 11
#define ADC_MAX_VALUE 255

//SPIN speeds
#define SINGLE_SPRINKLER_SPIN ADC_MAX_VALUE * 1
#define DOUBLE_SPRINKLER_SPIN ADC_MAX_VALUE * 0.66
#define TRIPLE_SPRINKLER_SPIN ADC_MAX_VALUE * 0.33

int SPIN_SPEED = 0;
int  SPIN_INCREMENT = ADC_MAX_VALUE * 0.33;

#define DEFAULT_LCD_ADDRESS 0x27
#define SDA_PIN 4
#define SCL_PIN 5
#define BASE_10_NUM 10
//i2c instances is i2c0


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
void displayMessage(LCD LCDUsed, const char LCDMessage[6], int cursorPosition);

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

    //SERVO initializer
    initializePin(SERVO_PIN, GPIO_FUNC_PWM, 0);
    uint sliceNum = (uint) pwm_gpio_to_slice_num(SERVO_PIN);

    //pwm_set_chan_level(sliceNum, PWM_CHAN_A, 240);

    multicore_launch_core1(manageIrrigation);

    while (true)
    {
        senseSoil(); 
        manageSprinklers();

        //togglePin(PICO_DEFAULT_LED_PIN, 4, 250);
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

    else if (direction == GPIO_FUNC_PWM) {
        gpio_set_function(pinNumber, GPIO_FUNC_PWM);
        uint sliceNum = (uint) pwm_gpio_to_slice_num(pinNumber);

        pwm_set_wrap(sliceNum, ADC_MAX_VALUE);
        pwm_set_enabled(sliceNum, true);
        pwm_set_chan_level(sliceNum, PWM_CHAN_A, 0);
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

/// @brief Handles reaction to sensor data by switching on sprinkklers if needed.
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
    LCD display;
    lcd_init(&display, DEFAULT_LCD_ADDRESS, SDA_PIN, SCL_PIN, i2c0);

    //string storage for seconds
    char stringSeconds1[2];
    char stringSeconds2[2];
    char stringSeconds3[2];

    while (true) {
        bool clearLCD = false;

        mutex_enter_blocking(&dataLocker);
        
        for (int thisSprinkler = 0; thisSprinkler < NUM_OF_SPRINKLERS; thisSprinkler++) { 
            if (isOff[thisSprinkler]) {
                continue;
            }

            else if (!((bool) core1WateringTimeRemaining[thisSprinkler])) {//when watering time reaches 0 the sprinkler is turned off                
                isOff[thisSprinkler] = true;
                thisSprinkler += SPRINKLER_0;

                gpio_put(thisSprinkler, GPIO_IN);

                thisSprinkler -= SPRINKLER_0;
                SPIN_SPEED -= SPIN_INCREMENT;
                uint sliceNum = pwm_gpio_to_slice_num(SERVO_PIN);
                pwm_set_chan_level(sliceNum, PWM_CHAN_A, SPIN_SPEED);
                pwm_set_enabled(sliceNum, true);
            }

            else {  
                --core1WateringTimeRemaining[thisSprinkler];
            }

            if (core1WateringTimeRemaining[thisSprinkler] < 10)
                clearLCD = true;

            if (core1WateringTimeRemaining[thisSprinkler] == 29) {
                SPIN_SPEED += SPIN_INCREMENT;
                uint sliceNum = pwm_gpio_to_slice_num(SERVO_PIN);
                pwm_set_chan_level(sliceNum, PWM_CHAN_A, SPIN_SPEED);
                pwm_set_enabled(sliceNum, true);
            }
        }

        mutex_exit(&dataLocker);

        if (clearLCD)
            lcd_clear(&display);

        //Gets string second values
        itoa(core1WateringTimeRemaining[0], stringSeconds1, BASE_10_NUM);
        itoa(core1WateringTimeRemaining[1], stringSeconds2, BASE_10_NUM);
        itoa(core1WateringTimeRemaining[2], stringSeconds3, BASE_10_NUM);

        //Area 0
        lcd_set_cursor_pos(&display, 0, 0);
        lcd_string(&display, "A0: ");
        lcd_string(&display, stringSeconds1);

        //Area 1
        lcd_string(&display, " A1: ");
        lcd_string(&display, stringSeconds2);

        //Area 2
        lcd_string(&display, " A2: ");
        lcd_string(&display, stringSeconds3);

        //Show display
        lcd_set_display(&display, true);
        
        sleep_ms(1000); //This is what actually ensures 30 seconds pass
    }
}

/// @brief Changes the state of the appropriate isOff[] element.
/// @param sprinklerIndex The index, in the various program arrays, of the sprinkler in question.
void updateIsOff(int sprinklerIndex) {

    mutex_enter_blocking(&dataLocker); //isOff is an intercore array that will be used here

    core1WateringTimeRemaining[sprinklerIndex] = 30;
    isOff[sprinklerIndex] = false;

    mutex_exit(&dataLocker);
}

void displayMessage(LCD LCDUsed, const char LCDMessage[6], int cursorPosition) {
    static int cursorLocation = 0;

    cursorLocation += cursorPosition;

    lcd_set_cursor_pos(&LCDUsed, 1, cursorLocation);
    lcd_string(&LCDUsed, LCDMessage);
}
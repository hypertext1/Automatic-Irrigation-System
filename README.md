# Automatic Irrigation System

<div>
 <p>A working prototype of a multi-core automated irrigation system designed to monitor soil moisture through sensors. It initiates watering of a particular area when the soil is considered "dry". The code for the system was loaded onto a Raspberry Pi Pico that controls all other electronics through a combination of code and general-purpose input/output (GPIO) pins.</p>
</div>

## Demo
 
<!-- BEGIN YOUTUBE-CARDS -->
[![Irrigation System Demonstration](https://ytcards.demolab.com/?id=tojR8nIXXlA&title=Irrigation+System+Demonstration&lang=en&timestamp=1797512993&background_color=%230d1117&title_color=%23ffffff&stats_color=%23dedede&max_title_lines=1&width=250&border_radius=5 "Irrigation System Demonstration")](https://www.youtube.com/watch?v=tojR8nIXXlA)
<!-- END YOUTUBE-CARDS -->

<p><strong>Note:</strong> The above image is a video thumbnail, please click the image to view the demo</p>

## System Architecture

* 2 cores of the Raspberry Pi Pico are used to manage processes independently.
* The main core manages soil moisture sensors, activates respective water pumps, and continuously checks soil moisture conditions.
* The secondary core is activated on system launch and runs continuously to manage irrigation activity.
* The secondary core manages the LCD display, watering countdowns, and switching off the water pumps once irrigation is completed.
* The 2 cores use a mutex to control access to the shared watering state, preventing race conditions.


## Technologies Used

<div>
  <img alt="C" width="30px" style="padding-right:10px;" src="https://cdn.jsdelivr.net/gh/devicons/devicon@latest/icons/c/c-original.svg" />
 <span>&nbsp;&nbsp;&nbsp;</span>
  <img alt="C" width="30px" style="padding-right:10px;" src="https://cdn.jsdelivr.net/gh/devicons/devicon@latest/icons/cplusplus/cplusplus-plain.svg" />   
</div>

## Features

* Soil moisture detection through 3 independent soil moisture sensors.
* Intruder detection through a single PIR sensor.
* Irrigation of 3 independent watering areas through 3 pairs of Raspberry Pi Pico-controlled water pumps and water sprinklers.
* Independent watering duration indication through a single LCD display.
* Intruder alert through a buzzer.
* Pump utilization indication through a servo motor that increases speed to indicate how many of the 3 independent areas are being watered (slowest when one area is being watered and fastest when all 3 are being watered).

## How it Works

### Irrigation
* As long as the Raspberry Pi Pico is on, its main core uses an infinite loop to obtain soil moisture data from the soil moisture sensors.
* When a soil moisture sensor detects a soil condition of "dry", the main core activates the GPIO pin that controls the area where that soil moisture sensor is located, activating the pump that is directly connected to said GPIO pin.
* This causes the water pump to send water to the respective sprinkler, watering the area.
* The second core of the Pico is used to control the LCD display so that it shows how much of the watering duration remains for each area.
* A servo motor is also activated. (This motor is responsible for indicating how many sprinklers are on by increasing the speed at which it operates as more sprinklers are made operational)
* Between updates to the countdown, the second core checks the shared watering state and updates the LCD when another sprinkler is activated.
* When the watering period for an area is complete, the second core switches the GPIO pin that controls that sprinkler's pump off, thus deactivating the sprinkler.
* If another sprinkler is watering, the watering continues.

### Intruder Detection
* The first core of the Raspberry Pi Pico is also responsible for sensing intruders.
* When an intruder is detected, it activates the GPIO pin that controls the intruder alert.
* It then switches on the GPIO pin associated with a buzzer that indicates an intruder.
* Once an intruder is no longer detected, the main core deactivates the buzzer.

## Known Issues

* Some water pumps may remain active after their watering duration expires. A likely cause is incorrect GPIO pin indexing in the pump deactivation logic.
* The intruder alert does not work reliably.
* The LCD display can behave unexpectedly when multiple sprinklers are on at once.
* Intruder detection only works when at least one sprinkler is in its waiting period (i.e., at least one area must not be currently being watered)

<!-- ## Challenges -->

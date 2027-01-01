# MegaMQTT

Use an Arduino Mega + Ethernet HAT to make Home Automation through MQTT  
You can automate : 
- Lights
- Roller Shutter
- Velux Roller Shutter
- Temperature sensor (DS18B20)
- PilotWire (French standard to "pilot" electric heater)
- Single relay

## What do you need ?

### Hardware

 - An Arduino Mega 2560 ![Mega 2560](https://raw.github.com/Domochip/MegaMQTT/master/img/mega.jpg)
 - An Ethernet HAT (W5100) ![Ethernet HAT](https://raw.github.com/Domochip/MegaMQTT/master/img/W5100%20hat.jpg)
 - Some Relay boards for 110/220V ![Ethernet HAT](https://raw.github.com/Domochip/MegaMQTT/master/img/relay%20board.jpg)
 - (Power)
 - (Ethernet cable)

### Software

 - Visual Studio Code
 - PlatformIO

## Make It

Plug Ethernet Hat on your Mega, power it and flash this sketch using VSCode/PlatformIO.

First start is configured to use DHCP (or fallback to `192.168.1.177` if DHCP communication failed)

Have a look at Serial output of your Mega and go to default webpage using IP

## Set it up

Open the web page of your Mega (its IP is written on Serial output) :

- **Devices** shows the state of your HADevices and controls them
- **Configuration** changes the settings, and can export them to a file or import them

The Mega restarts when a new configuration is saved. During this restart, outputs are off then Roller Shutters are closed completely.

### Password

There is no password by default : everybody on your network can use the web page. Set `Web password` in Configuration to protect it, then use `admin` as user name.  
The Mega can't do HTTPS, so this password can be read by someone who is able to spy your network : don't use a password that you use elsewhere, and don't make the Mega reachable from Internet.

Password forgotten ? Send `reset password` through Serial (115200 bauds), then set a new one in the web page before the next restart.

### Configuration file

The configuration is a JSON like this example (the one that you can export and import) : 

```json
{
    "System": {
        "name": "MegaMQTT1",
        "ip": "192.168.1.176"
    },
    "MQTT": {
        "hostname": "192.168.1.19",
        "port": 1883,
        "username": "",
        "password": "",
        "baseTopic": "MegaMQTT"
    },
    "HADevices": [
        {
            "type": "RollerShutter",
            "id": "VR0",
            "pins": [22,23,24,25],
            "travelTime": 30,
            "invert": true
        },
        {
            "type": "RollerShutter",
            "id": "VR1",
            "pins": [26,27,28,29],
            "travelTime": 35,
            "velux": true
        },
        {
            "type": "Light",
            "id": "L0",
            "pins": [2,11],
            "pushbutton": false
        },
        {
            "type": "DS18B20Bus",
            "id": "DSB0",
            "pin": 3
        },
        {
            "type": "PilotWire",
            "id": "PW0",
            "pins": [30,31]
        },
        {
            "type": "DigitalOut",
            "id": "D0",
            "pin": 13
        }
    ]
}
```

The configuration is checked before being saved, and refused with an explanation if something is wrong.  
Limits :
- 1535 characters maximum (spaces and line breaks are not counted)
- usable pins are 2 to 49, except 10 (others are used by Serial and Ethernet), and each pin can be used only once
- `id` of each HADevice must be unique, without `/`, `+` or `#`

Passwords are never given by the Mega : in an exported file they are replaced by `true`, which means "keep the current password" when the file is imported.

### HTTP requests

The web page uses these requests, which can also be used by scripts (with user `admin` if there is a password) :

|Request|Description|
|--|--|
|GET /status|state of the system and of all HADevices|
|POST /command|`{"id":"L0","command":"1"}` : same commands as MQTT|
|GET /config|current configuration|
|POST /config|check then save a new configuration, and restart|

POST requests must have the header `Content-Type: application/json`.

## System

|ID|Type/Size|Description|
|--|--|--|
|name|16 char|name of the mega to identify it only|
|ip|Text|(optional) fix IP configuration (DHCP if empty or non existent)|
|password|16 char|(optional) password of the web page|

## MQTT

|ID|Type/Size|Description|
|--|--|--|
|hostname|32 char|ip or dns name of the MQTT broker|
|port|integer|TCP port of the MQTT server (standard default is 1883)|
|username|integer|(optional) MQTT username if required by broker|
|password|integer|(optional) MQTT password if required by broker|
|baseTopic|16 char|prefix used in all MQTT subscribe/publish|
|discovery|boolean|(optional) false to disable Home Assistant discovery|

All published messages are retained, so the last state of each HADevice is always available.  
`{MQTT BaseTopic}/status` contains `online` or `offline` (published by the broker when the connection is lost).

## Home Assistant

HADevices are automatically added to Home Assistant if its MQTT integration uses the default discovery prefix (`homeassistant`) :

|HADevice|Home Assistant entity|
|--|--|
|Light|light|
|RollerShutter|cover|
|DS18B20Bus|one temperature sensor for each DS18B20|
|PilotWire|select (Arrêt, Hors gel, Eco, Confort)|
|DigitalOut|switch|

- a DS18B20 added on the bus is announced at next connection to the broker (restart the Mega to force it)
- when a HADevice is removed, renamed or its type is changed, the old entity must be deleted by removing the retained message `homeassistant/+/megamqtt_{MAC address}/{HADevice ID}/config` from the broker

## HADevices

HADevices are "logical devices" like a Roller Shutter or a Light

You can configure multiple devices of each type in the configuration JSON.

### Light

JSON requirements :  

|ID|Type/Size|Description|
|--|--|--|
|type|fixed value|Light|
|id|16 char|unique identifier of this HADevice|
|pins|2 integers|array of pin numbers : [button,Light relay]|
|pushbutton|boolean|(optional) true for push button (button with spring)|
|invert|boolean|(optional) true to invert output|

MQTT publication :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/state|0 \| 1|0 : light is off ; 1 : light is on|

MQTT subscribtion :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/command|0 \| 1 \| t|0 : power off light ; 1 : power on light ; toggle light|

### RollerShutter

JSON requirements :  

|ID|Type/Size|Description|
|--|--|--|
|type|fixed value|RollerShutter|
|id|16 char|unique identifier of this HADevice|
|velux|boolean|(optional) true for Velux SSL or SML RollerShutter|
|pins|4 integers|array of pin numbers : [buttonUp,buttonDown,Direction relay,Power relay]<br>(velux type : [buttonUp,buttonDown,Roller Up relay,Roller Down relay])|
|travelTime|integer|time in seconds for your Shutter to open completely (1 to 255)|
|invert|boolean|(optional) true to invert output|

MQTT publication :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/state|0->100| position of the roller shutter (%)|

MQTT subscribtion :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/command|0->100 \| s|Move the Roller Shutter to the desired position (%) ; s : stop|

At startup, the Roller Shutter is closed completely to know its position. A command received meanwhile is executed just after.  
To protect the motor, there is a pause of 0.5 second before reversing the movement, and before the closing done at startup.

#### Wiring

**Mains voltage is dangerous : switch off the circuit breaker before any work, and ask an electrician if you are not sure.**

Diagrams use the pins of the configuration example, and show relays when they are off. Buttons are connected between their pin and GND, without resistor.  
If relays of your board are on when their input is LOW (common on boards with optocouplers), set `invert` to true.

Normal Roller Shutter : the Power relay feeds the motor, the Direction relay chooses the up or down wire, so both can never be fed together. The motor must have its own limit switches.

![Normal Roller Shutter wiring](img/roller-shutter-normal.svg)

|Movement|Power relay|Direction relay|
|--|--|--|
|up|on|on|
|down|on|off|
|stopped|off|on or off|

Velux Roller Shutter : direction is given by the polarity of the 24V DC supply. If the shutter moves the wrong way, swap the 2 wires of the motor.

![Velux Roller Shutter wiring](img/roller-shutter-velux.svg)

|Movement|Up relay|Down relay|Wire 1|Wire 2|
|--|--|--|--|--|
|up|on|off|+24V|0V|
|down|off|on|0V|+24V|
|stopped|off|off|0V|0V|

This wiring is for the SML model (about 1A per motor) and is not supported by Velux. A shutter already paired with a Velux control unit (KUX) may ignore the polarity until it is reset to factory settings.

### DS18B20Bus

JSON requirements :  

|ID|Type/Size|Description|
|--|--|--|
|type|fixed value|DS18B20Bus|
|id|16 char|unique identifier of this HADevice|
|pin|1 integer|pin number of the OneWire bus|

MQTT publication :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/temperatures/{ROMCode}/temperature|-55.00->125.00|temperature (°C)|

If multiple sensors are on the Bus, all temperatures are published.  

### PilotWire

JSON requirements :  

|ID|Type/Size|Description|
|--|--|--|
|type|fixed value|PilotWire|
|id|16 char|unique identifier of this HADevice|
|pins|2 integers|array of pin numbers : [Positive relay,Negative relay]|
|invert|boolean|(optional) true to invert output|

MQTT publication :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/state|0->99|current Order value (0-10 : Arrêt ; 11-20 : Hors Gel ; 21-50 : Eco ; 51-99 : Confor)|

MQTT subscribtion :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/command|0->99|requested PiloteWire Order (0-10 : Arrêt ; 11-20 : Hors Gel ; 21-50 : Eco ; 51-99 : Confor)|

### DigitalOut

JSON requirements :  

|ID|Type/Size|Description|
|--|--|--|
|type|fixed value|DigitalOut|
|id|16 char|unique identifier of this HADevice|
|pin|1 integer|pin number of the output to control|
|invert|boolean|(optional) true to invert output|

MQTT publication :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/state|0 \| 1|0 : output is off ; 1 : output is on|

MQTT subscribtion :  

|topic|data|Description|
|--|--|--|
|{MQTT BaseTopic}/{HADevice ID}/command|0 \| 1|0 : power off output ; 1 : power on output|
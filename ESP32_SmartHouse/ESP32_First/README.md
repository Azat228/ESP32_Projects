# ESP32 Smart Room Light

An ESP32 that controls a real WiZ smart bulb over the local network. The light turns on when the room is dark and someone moves, and it can also be controlled from a web page or a Telegram bot.

Code comments and the bot's messages are in Russian.

## Features

- **Automatic light:** turns on with motion in the dark, turns off 10 seconds after the last motion
- **Three modes:** Auto, always on, always off
- **Web page** for phones on the same Wi-Fi network
- **Telegram bot** that only answers the user IDs you list
- **Signed WiZ commands** (HMAC-SHA256), which newer bulb firmware requires
- **Finds the bulb by itself** if its IP address changes

## Hardware

| Part | Notes |
|---|---|
| ESP32 Dev Module (ESP32-WROOM-32) | 2.4 GHz Wi-Fi only |
| WiZ-compatible smart bulb | tested with Gauss Smart Home E14 |
| HC-SR501 motion sensor | |
| Photoresistor + 10 kOhm resistor | |
| LED + 360 Ohm resistor | optional, shows what the board decided |

## Wiring

| ESP32 pin | Connects to |
|---|---|
| D34 | the point between the photoresistor and the 10 kOhm resistor |
| D27 | HC-SR501 OUT |
| D23 | LED through the 360 Ohm resistor, then GND |
| VIN (5 V) | HC-SR501 VCC |
| 3V3 | other leg of the photoresistor |
| GND | HC-SR501 GND, other end of the 10 kOhm resistor |

```
3V3 -- photoresistor --+-- 10 kOhm -- GND
                       |
                      D34
```

The bulb is not wired to the ESP32. It stays in a normal lamp with the switch always on, and all commands go over Wi-Fi.

## Setup

1. In Arduino IDE, install the **esp32** board package by Espressif and select **ESP32 Dev Module**.
2. In the Library Manager, install **UniversalTelegramBot** and **ArduinoJson**.
3. Add the bulb to the WiZ app, on the same 2.4 GHz network as the ESP32.
4. Copy `secrets_example.h` to `secrets.h` and fill it in:

| Name | Where to get it |
|---|---|
| `WIFI_NAME`, `WIFI_PASSWORD` | your 2.4 GHz network |
| `BOT_TOKEN` | @BotFather in Telegram |
| `USERS` | Telegram IDs allowed to use the bot |
| `LAMP_IP` | bulb settings in the WiZ app, or your router |
| `LAMP_KEY` | WiZ app: Settings > Integrations > Local integrations. Export the home and copy `udp_signing_key` from the JSON file |

5. Upload the sketch. If you see `No serial data received`, hold the **BOOT** button while it says `Connecting...`.
6. Open the Serial Monitor at **115200**. It prints the address of the web page.

`secrets.h` is in `.gitignore`. Never commit it.

## Telegram commands

| Command | What it does |
|---|---|
| `/status` | light level, motion, lamp state, connection to the bulb |
| `/auto` | the sensors decide |
| `/on` | always on |
| `/off` | always off |

## Settings

At the top of `ESP32_First.ino`:

- `DARK_LEVEL`: below this reading the room counts as dark. Check `/status` with the light on and off and choose a value in between.
- `LIGHT_TIME`: how long the light stays on after motion, in milliseconds.

## How the bulb control works

The ESP32 sends JSON commands over UDP to port 38899:

```json
{"method":"setPilot","env":"pro","params":{"state":true,"sigTs":1798792231},"hmac":"..."}
```

`sigTs` is the current time and `hmac` is a signature of `params` made with the key from the WiZ app. The board gets the exact time from the internet, because the bulb rejects old signatures.

If the bulb does not confirm a command, the board sends it again. It also repeats the current state every 10 seconds, so changes made in the WiZ app are overridden.

## Troubleshooting

| Serial Monitor shows | Meaning |
|---|---|
| `-32602 Invalid params` | the command was not signed: check that you uploaded the latest code |
| `Лампа не приняла подпись` | wrong `LAMP_KEY` |
| `Ищу лампу...` again and again | the bulb does not answer: check its power, the Wi-Fi network and "Allow local communication" in the WiZ app |
| `Жду точное время из интернета...` | wait a few seconds, or check the internet connection |

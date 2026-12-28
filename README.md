# Car Transport 2.0

![Car Transport](images/00-thumbnail.jpg)

Carry cars and motorcycles on trucks, trailers and pickups. Ramps, tailgates, cargo clearing and tie-down, all from one small list.

**Offline story mode only.** Menu and messages in English or Portuguese.

**Download:** [CarTransport-2.0.zip](https://github.com/srkoliveira/car-transport/releases/latest)

## Requirements
- ViceHook 0.27.0 or newer
- Kerosene 0.13.5 or newer (optional, for the in-game menu)

Made for the unofficial PC version, build 1.0.2.1.

## Install
1. Download the zip and copy `CarTransport.asi` to your mods folder, the one that holds `ViceHook.dll`. Coming from 1.11? Replace the old file.
2. Start the game and load your save.
3. Turn the mod on: F4 > Addons > Car Transport > Enabled. **It is off by default.**

Without Kerosene, open the ViceMenu page "Car Transport".

## Keys
| Action | Keyboard | Controller |
|---|---|---|
| Open the list | Enter | A |
| Move in the list | Up and Down arrows | D-pad |
| Choose | Enter | A |
| Go back | Ctrl, Backspace or Esc | B |

## How to use
1. **Park a flatbed** with free space behind it, and get out.
2. **Walk up to its rear.** The prompt shows Truck, Pickup, Trailer or Flatbed at the bottom right. Press **Enter**.
3. **Cargo in the way?** Choose **Clear**.
4. Choose **Create ramp**, or **Open tailgate** if it has one that reaches the ground.
5. **Drive your car up slowly** and get out.
6. Walk to the rear again, press Enter and choose **Tie down**.
7. Choose **Put ramp away** or **Close tailgate**, and drive away.
8. **To unload,** stop, bring the ramp or the tailgate back, choose **Release** and drive the car down.

![How to load a car](images/01-tutorial.jpg)

## The list
It only shows what works on that vehicle.

| Option | What it does |
|---|---|
| Open tailgate / Close tailgate | Moves the tailgate. If a car on top blocks it, the tailgate is hidden and comes back when you open it |
| Create ramp / Put ramp away | Puts a ramp behind an open flatbed. On the Wastelander, the tailgate opens first |
| Open tailgate and ramp | On pickups: opens the tailgate and adds wooden planks for a motorcycle |
| Clear | Removes cargo and loose objects |
| Tie down / Release | Holds the vehicle on top, so it does not slide off on the road |

![What each option does](images/02-options.jpg)

## Vehicles
**Trucks:** Mule, Iota, Biff, Benson, Rubble, Tipper, MB2-10, Yankee and Wastelander, with an open flatbed or a ramp tailgate.

**Trailers:** flatbed semi-trailer, gooseneck, car trailer, motorcycle trailer, quad trailer and Wyman trailer.

**Pickups, with a motorcycle:** Bison (all versions), Bobcat XL, Caracara 4x4, Contender, Crawler, Declasse 500, Ganado, Kamacho, Montagne, Picador, Rancher, Rebel, Reclaimer, Reclaimer Classic, Riata, Riata Classic, Sandking 4-door, Sandking XT, Slamvan, Walton, Yosemite and Yosemite 1500.

Closed boxes and dump beds are ignored.

Used in the game so far: ramps on the Mule, Iota, Biff, Benson, Rubble, MB2-10, Wastelander and flatbed semi-trailer, tailgates on the Mule and on the car, quad and Wyman trailers, and motorcycle planks on the Caracara 4x4, Contender, Crawler and Sandking 4-door. The other vehicles were measured in the game, but not every option was tried on each one.

![Works with](images/03-works-with.jpg)

## Menu
- Enabled
- Create a vehicle: pick a truck, trailer or pickup, and its body. The list also has "Delete everything I made"
- Lock the truck with the ramp: the truck stays put while a car drives up. Off by default
- Language: English or Portuguese

## Known bug
When you tie down a car or motorcycle, its wheels drop. You can also drive without tying it down, but the vehicle may fall off now and then, depending on your speed.

## Good to know
- Offline story mode only.
- Drive up the ramp slowly. On some trucks the wheels may sink a little into the deck.
- Drive more than 5 m away and the ramp disappears by itself.
- The prompt only shows when you stand still, on foot, behind a parked vehicle.
- Clear removes things for good. It never deletes vehicles. If something may belong to a mission, it asks you to choose Clear again.
- Release and unload before you save the game.
- If you go far from a truck you created, the game may remove it, with the car on top.

## If something goes wrong
Close the game, add the line `log=1` under `[options]` in `CarTransport.ini`, and do it again. Then send me `CarTransport-log.txt` and `ViceHook.log`, from your mods folder, and tell me which truck it was.

## Uninstall
Release what is tied down, then delete `CarTransport.asi` and `CarTransport.ini`, and `CarTransport-log.txt` if you have one.

## Build
Windows, Visual Studio 2022 with C++ and CMake 3.21 or newer. Run `build.cmd`. It builds two versions and tests them in ViceHook's simulator, without the game:

- `build/public/Release/CarTransport.asi`: the one to use, the same as the download
- `build/Release/CarTransport.asi`: for development, with the Tests and Debug pages

What is where:

- `src/plugin.cpp`: the mod
- `src/deck.h`: finds and measures the deck of a truck
- `src/carriers.h`, `src/bodies.h`, `src/loads.h`: vehicles, truck bodies and cargo
- `sdk/`: the parts of the ViceHook SDK and Kerosene's addon header used to build

Code comments are in Portuguese.

## License
The mod's own code is MIT, see `LICENSE`. `sdk/` and the data taken from third parties keep their own licenses, see `licenses`.

## Credits
Built with the ViceHook SDK (MIT) and Kerosene's addon header (MIT). Native names adapted from the GTA VI NativeDB of ScriptHook VI (CC BY 4.0). Cargo part list read from Kerosene's data (MIT). Code, texts and thumbnail made with the help of AI. The other pictures use real screenshots; the list in the tutorial is a drawing. See `licenses`.

Not affiliated with Rockstar Games, Take-Two, Kerosene or ViceHook.

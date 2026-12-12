# Need for Speed: The Run on Android

The Xbox 360 version of *The Run* boots on an OPPO Find X10. You can get out of the crusher, get into the car and drive with the touchscreen. **Driving is still around 10 to 12 FPS**, so this is a build to try out if you're curious about the port. I wouldn't recommend trying to finish the game on it yet.

![The opening getaway on the Find X10 with the touch controls visible](docs/getaway.jpg)

## What it feels like

The menus give a pretty good first impression. They run at about 30 FPS, the music plays smoothly and you can swipe through the options. The opening cinematic usually lands somewhere between 16 and 27 FPS. You can hear the scene carry on even when the picture starts to stutter.

The biggest drop comes when you take the wheel. At 12 FPS you're getting a new picture roughly every 83 milliseconds. It's hard to judge how much to steer when the car has already moved by the time you see the result. That's the part I most want to improve.

## Playing on a touchscreen

![An in-game capture of the tap prompt during the crusher escape on the Find X10](docs/escape-prompt.jpg)

During the escape, the driving controls disappear and a prompt shows up near the action. Hold a **Tap** prompt to repeat it. For **Swipe**, drag up and keep your finger down until the prompt changes. A quick flick can leave Jack stuck in the car. **Hold** works with one finger.

Once you're driving, steer with your left thumb and use the gas and brake on the right. If the game misses the switch to driving controls, tap with three fingers to bring up the full controller. Tap with three fingers again to go back.

## What still looks wrong

- Black strips sometimes cut across faces and cars in the opening scene. Shadows can have hard, stair-stepped edges.
- Some roads are much too dark. Grass and trees have also turned up in the middle of the street.
- Loading text can break up into fragments. A few transitions sit on one picture long enough to look frozen.

## How it runs

The Xbox 360 PowerPC code is recompiled ahead of time for ARM64. It runs locally on the phone. ReXGlue handles the Xbox system calls and translates graphics work to Vulkan, so there's still a cost to reproducing what the console did.

The PC build is useful for checking the same scenes. On a Radeon it made it through the kitchen, car selection and the start of the Nob Hill race at around 30 FPS. The phone measurement above is from the opening getaway on the Find X10. Those are different scenes on different hardware.

Right now the phone spends a lot of each frame waiting for the GPU to finish writing data the game needs. Reusing the buffers got rid of repeated allocations, but the wait is still there. The goal is a steady **30 FPS while driving** without bringing back the lighting and scenery bugs.

## Building it yourself

The [Android app](android-game), [PC host](pc), and [modified ReXGlue runtime](rexglue-sdk-source) are here. The [build guide](docs/build.md) walks through generating the C++ from your own Xbox 360 copy. Both builds use the same [game fixes](tools/guest.patch).

I tested the European release with media ID `264F3B05`. There are no game files or ready-to-play downloads in this repo.

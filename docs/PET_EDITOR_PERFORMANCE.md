# Pet editor performance

In Create a Pet, some breeds run slower than others. The slowdown is constant and depends on the
breed.

## Why

The limit is the processor, not the graphics card. Lowering the resolution to 1x changed nothing.

Most of the time goes into the game's own code, largely preparing the pet's model again for every
frame. Slower breeds likely have more to prepare, such as longer fur.

The previous version, 1.2, lost more time in two other places:

- **Memory:** for every frame, the game tells the GC processor to write its prepared data back to
  memory, 32 bytes at a time, and each of those steps was handled separately
- **Graphics thread:** it went to sleep whenever it ran out of work, and waking it up again took
  about 20% of the processor thread's time with the Birman

## What 1.2.1 changed

- The memory steps are handled in groups, and data that can't contain code skips the code check
- The graphics thread waits 100 microseconds for more work before it sleeps

Neither change required the game to be built again.

## Results

| Breed | 1.2 | 1.2.1 |
|---|---|---|
| Abyssinian | 52 FPS (87% speed) | 60 FPS (100%) |
| Beagle | 26 FPS (43%) | 60 FPS (100%) |
| British Blue | 25 FPS (41%) | 60 FPS (100%) |
| Birman | 21 FPS (39%) | 49 FPS (90%) |

Measured for 13 seconds per breed with the Linux version on a ROG Ally handheld with an AMD Ryzen Z2 A,
plugged in, in performance mode: 1080p, 16:9, antialiasing off, 60 FPS.

Some of the Birman's frames take the game longer than one screen refresh, which works out to about
54 FPS at full game speed.

## 30 FPS workaround

Settings > Frame rate > 30 FPS makes the game wait two screen refreshes for each frame. The game
measures the time each frame took, so its speed, clock and movies stay the same. With this
setting, the Birman runs at a steady 30 FPS and 100% speed on the same handheld.

However, holding a direction in a list moves slightly slower at 30 FPS.

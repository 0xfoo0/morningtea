A simple program that presses a fake function key at a fixed interval on 
macOS / linux (X11 only) / Windows to prevent screensaver or locking.

Wayland seems to need more convoluted solution and right now I don't have a devices running wayland yet. 

# Build and usage

`make`. There is no support for cross-compiling. Use the binary by launching it:

```
./jiggle              # every 500s, the first action happens immediately at program startup
./jiggle -t 5m        # every 5 minutes instead
./jiggle -t 30s -m    # cursor fallback: move and move back cursor by 1px, if keypress doesn't prevent the sleep
./jiggle -v           # without -v, `jiggle` prints nothing, not even errorss. Exit code: 0 ok, 1 runtime/setup failure, 2 bad arguments
```

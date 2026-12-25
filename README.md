A simple program that presses a fake function key at a fixed interval on 
macOS / linux (X11 only) / Windows to prevent screensaver or locking.

Wayland seems to need more convoluted solution and right now I don't have a devices running wayland yet. 

# Build and usage

`make`. There is no support for cross-compiling. Use the binary by launching it:

```
./moreningtea              # every 500s, the first action happens immediately at program startup
./moreningtea -t 5m        # every 5 minutes instead
./moreningtea -t 30s -m    # cursor fallback: move and move back cursor by 1px, if keypress doesn't prevent the sleep
./moreningtea -v           # without -v, `jiggle` prints nothing, not even errorss. Exit code: 0 ok, 1 runtime/setup failure, 2 bad arguments
```

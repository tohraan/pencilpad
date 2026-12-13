#!/bin/sh
cd "$(dirname "$0")" && clang -fobjc-arc -O1 -w PencilPad.m Film.m -framework Cocoa -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework CoreImage -framework QuartzCore -framework IOKit -o PencilPad.new && mv PencilPad.new PencilPad

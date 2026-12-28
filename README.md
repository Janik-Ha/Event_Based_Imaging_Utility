# Event-Based Imaging Utility

This is a small C++20 project for working with data from event cameras (also called DVS or
neuromorphic cameras). It can read event streams, split them into time windows, and turn
them into images or videos. It can also turn an ordinary video into simulated events. I wanted
to make it easier to inspect event-camera data without needing a large library or extra
dependencies.

> **Status: early development.** The core types, CSV, DAT, EVT2 and EVT3 files,
> rendering, time windows, PNG output, MP4 video export, and simulating events from video are
> implemented and have tests. The items in the [Roadmap](#roadmap) are ideas for later and are
> not available yet. Some interfaces may still change.

## What an event camera produces

A normal camera sends complete images at a fixed rate. In an event camera every pixel works
on its own and sends a message when its brightness has changed enough. This means a still
scene produces very few events (only noise), while a moving edge produces many.

"Enough" is measured on a logarithmic scale. A pixel remembers the brightness `I_last` from
its last event and fires again when

```text
|log(I) - log(I_last)| >= C
```

where `C` is the contrast threshold, often around 0.2 to 0.3. The logarithm means that the
relative change counts, so the camera works in dim and bright scenes alike. After an event the pixel is blind for a short time, called the refractory period.

Each event has a timestamp in microseconds, a pixel location, and a direction:

| Field       | Type      | Meaning                                         |
|-------------|-----------|-------------------------------------------------|
| `timestamp` | `int64_t` | microseconds                                    |
| `x`, `y`    | `uint16_t`| pixel position, origin top-left                 |
| `polarity`  | `float`   | `1` = brighter (ON), `0` = darker (OFF)         |

An event does not say how strong the change was. A bigger change gives **more events** from
the same pixel, not a stronger one. As an extension for simulated or processed data, this
library also accepts polarities between 0 and 1: `0.5` means no change, and values further
from `0.5` mean a stronger one. Real cameras never produce these values, and the camera file
formats cannot store them.

## Features

| Area      | Available now                                                         |
|-----------|-----------------------------------------------------------------------|
| Input     | CSV, Prophesee DAT and Prophesee RAW (EVT2 and EVT3), all behind `io::EventSource` |
| Output    | CSV, Prophesee DAT and Prophesee RAW (EVT2), all behind `io::EventSink` |
| Time      | `core::time_slice` (binary search), fixed or overlapping time windows |
| Rendering | Events to RGB image: latest event, net change or fading; configurable colours |
| Images    | PNG (gray or RGB, no external library)                                |
| Video     | MP4 / MKV / MOV via ffmpeg (H.264, `yuv420p`), optional at runtime    |
| Simulation | Ordinary video to events, with contrast threshold, refractory period and noise; as a file or live in a window |
| Tests     | Catch2 unit tests for every module; ffmpeg tests skip if it is missing |

## Requirements

- CMake 3.21 or newer
- A C++20 compiler. Tested with MinGW-w64 GCC 13.2 on Windows 11 and GCC 13.3 on Ubuntu
  24.04; MSVC and Clang are expected to work but have not been tested yet.
- [Ninja](https://ninja-build.org/) (recommended, any CMake generator works)
- Internet access on the first configure: the tests download
  [Catch2](https://github.com/catchorg/Catch2) v3.7.1 through CMake `FetchContent`.
- Optional: Python 3, to generate the moving-dot sample data.
- Optional: [ffmpeg](https://ffmpeg.org/) with `ffprobe`, to read and write videos. The build
  does not need it; only `ebi_render_video`, `ebi_video_to_events`, `ebi_live` and the video
  tests use it at runtime. On Ubuntu: `sudo apt install ffmpeg`. On Windows:
  `winget install Gyan.FFmpeg`, then open a new terminal and check `ffmpeg -version`.

The library itself does not need any third-party libraries.

## Building

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

To choose a compiler explicitly, such as MinGW on Windows, add
`-DCMAKE_CXX_COMPILER=g++` to the first command. To skip the tests and avoid downloading
Catch2, add `-DEBI_BUILD_TESTS=OFF`.

### Running the tests

```sh
ctest --test-dir build --output-on-failure
```

The video tests need `ffmpeg` and `ffprobe` on your `PATH`. If they are missing, those tests
are skipped; the other tests can still run.

## Quick start

Build first, then from the repository root:

### 1. Read a CSV file

```sh
./build/ebi_smoke examples/sample.csv
# 3 events
# last: t=400 x=12 y=21 p=1
```

### 2. Generate test data

`make_dot_csv.py` simulates a bright disc on a dark background, moving along a sine-shaped
path on a 160 × 120 sensor. Pixels the disc moves onto produce ON events, and pixels it leaves
produce OFF events. The script uses the pixel rule from above, with slightly different
thresholds per pixel, a refractory period and some noise. The constants at the top of the
script change all of these. There is already a generated copy in `examples/dot.csv`.

```sh
python examples/make_dot_csv.py > examples/dot.csv
```

### 3. Render events into one PNG

```sh
# usage: ebi_render_csv <in> <out.png> <width> <height> [t_begin_us t_end_us] [latest|accumulate|decay]
./build/ebi_render_csv examples/dot.csv all.png 160 120
./build/ebi_render_csv examples/dot.csv window.png 160 120 60000 64000
./build/ebi_render_csv examples/dot.csv fading.png 160 120 40000 64000 decay
```

The first image shows the dot's full path. The second shows a 4 ms time window, where you
can see a ring with a red leading edge and a blue trailing edge. The third shows a longer
window in which older events fade out. See [Render modes](#concepts) for the last argument.

### 4. Render a sequence of frames

```sh
# usage: ebi_render_frames <in> <out_dir> <width> <height> <window_us>
./build/ebi_render_frames examples/dot.csv frames 160 120 10000
# 12 frames written to frames
```

Each frame uses `window_us` microseconds of events. A shorter window makes more frames with
fewer events in each one. A longer window makes fewer frames, and moving objects leave
longer trails.

### 5. Render a video you can watch

```sh
# usage: ebi_render_video <in> <out.mp4> <width> <height> <window_us> [fps]
./build/ebi_render_video examples/dot.csv dot.mp4 160 120 10000
# 12 frames written to dot.mp4
# playback speed: 0.3x real time

./build/ebi_render_video examples/dot.csv smooth.mp4 160 120 2000 60
# 60 frames written to smooth.mp4
# playback speed: 0.12x real time
```

Each frame covers `window_us` of event time and is shown for `1/fps` seconds. The playback
speed is `window_us × fps` (with `window_us` converted to seconds). The example prints the
speed when it finishes. For example, a 10 ms window at 30 fps plays at 0.3× real time.

To write a video, the output file must be writable and its folder must already exist. If
`ffmpeg` is missing, the program prints an error and exits.

### 6. Turn a video into events

```sh
# a test video: a white square moving to the right
ffmpeg -f lavfi -i "color=gray:s=320x240:r=100:d=1" -f lavfi -i "color=white:s=40x40:r=100:d=1" -filter_complex "[0][1]overlay=x=20+240*t:y=100" square.mp4

# usage: ebi_video_to_events <in.mp4> <out> [threshold]
./build/ebi_video_to_events square.mp4 square.raw
# 100 frames, 320x240, 90555 events written to square.raw

./build/ebi_render_video square.raw square_events.mp4 320 240 10000
# 99 frames written to square_events.mp4
# playback speed: 0.3x real time
```

The extension of the output file selects the format: `.csv`, `.dat` or `.raw`. The render
programs from the steps above read all three as well. A lower threshold gives more events.

Between two frames the brightness is assumed to change evenly, so the time of an event is an
estimate. Videos with a high frame rate (100 fps or more) give more realistic events. The
timestamps follow the playback speed of the file, so a slow-motion clip gives slow events.

### 7. Convert between file formats

```sh
# usage: ebi_convert <in> <out> [width height]
./build/ebi_convert square.raw square.csv
# 90555 events written to square.csv

./build/ebi_convert examples/dot.csv dot.raw 160 120
# 13229 events written to dot.raw
```

The file extensions select the formats. A CSV file does not store the image size, so give the
width and height when you convert one to `.dat` or `.raw`. A `.raw` output is always EVT2, so
this also turns an EVT3 recording into EVT2. Only the events are copied, not trigger signals or
the camera details in the header.

### 8. Watch the events of a video live

```sh
# a test video: a white square swinging around for 10 seconds
ffmpeg -f lavfi -i "color=gray:s=320x240:r=100:d=10" -f lavfi -i "color=white:s=40x40:r=100:d=10" -filter_complex "[0][1]overlay=x=140+120*sin(3*t):y=100+60*cos(2*t)" swing.mp4

# usage: ebi_live <in.mp4> [threshold]
./build/ebi_live swing.mp4
# 1000 frames, 1113541 events, 9.99 s of video shown in 9.99758 s
```

The video takes the place of a camera: it plays at normal speed, and a window shows its events as
they are simulated. Older events fade out within 30 ms. Press `q` in the window or close it to
stop; ffmpeg may then print a few harmless "Broken pipe" lines.

The last line of output tells you whether your computer kept up. If showing the video took longer
than the video itself, use a smaller one. The window is `ffplay`, which is part of ffmpeg.

## Using the library

```cpp
#include <cstdint>
#include <string>
#include <vector>

#include "io/csv.hpp"
#include "io/png.hpp"
#include "render/frame_builder.hpp"

int main()
{
    io::CSVReader reader("examples/dot.csv");
    const std::vector<core::Event> events = io::read_all(reader);

    render::RenderSettings colors;           // white background, red ON, blue OFF
    colors.background = {0, 0, 0};          // ...or pick your own

    render::FrameSettings frames;
    frames.window_us = 10'000;               // 10 ms of events per frame

    const render::FrameBuilder builder(render::Renderer({160, 120}, colors), frames);

    int index = 0;
    builder.for_each_frame(events, [&](const core::Image &image, std::int64_t /*window_begin_us*/)
    {
        io::write_png("frame_" + std::to_string(index++) + ".png", image);
    });
}
```

### In your own CMake project

```cmake
set(EBI_BUILD_TESTS OFF)
add_subdirectory(path/to/Event_Based_Imaging_Utility)
target_link_libraries(your_app PRIVATE ebi::ebi)
```

Linking `ebi::ebi` gives you the include path and C++20 automatically.

## Concepts

**Reading events.** Each input format uses the `io::EventSource` interface:

- `read(std::span<core::Event> out)` fills a buffer you provide and returns how many events
  it wrote. It can return fewer events than you asked for, or even zero, before it is done.
- `done()` becomes true when there are no more events to read.

Keep reading until `done()` is true rather than stopping when one call returns zero. The
buffer is provided by the caller, so this interface does not allocate a new buffer for each
read. For finite sources such as files, `io::read_all(source)` handles the loop for you.

**Writing events.** Each output format uses the `io::EventSink` interface with `write(events)`
and `close()`. `io::copy_events(source, sink)` converts one file into another:

```cpp
io::DATReader source("recording.dat");
io::CSVWriter sink("recording.csv");
io::copy_events(source, sink);
```

If an event cannot be stored in the format, `write` throws `std::invalid_argument` and writes
nothing of that call.

**Choosing the format by file extension.** `io::open_source(path)` and
`io::open_sink(path, resolution)` pick the reader or writer for `.csv`, `.dat` and `.raw`. Any
other extension throws `std::invalid_argument`. For a `.raw` file, `open_source` reads the header
to choose between EVT2 and EVT3; `open_sink` always writes EVT2.

**Render modes.** An image has one colour per pixel, but a pixel can have many events in one
time window. `RenderSettings::mode` decides what happens then:

| Mode         | Colour of a pixel                                                        |
|--------------|--------------------------------------------------------------------------|
| `latest`     | ON or OFF colour of its last event (default)                             |
| `accumulate` | Number of ON events minus number of OFF events: the net brightness change. Full colour at `full_scale` events. |
| `decay`      | Colour of its last event, fading with the event's age. `decay_us` sets how fast. |

**Writing video.** `video::VideoWriter` sends `core::Image` frames to ffmpeg through a pipe.
It works with images, so you can use it with frames made from events or another source:

```cpp
video::VideoWriter writer("out.mp4", core::Resolution{160, 120}, video::VideoSettings{.fps = 30});
builder.for_each_frame(events, [&](const core::Image &image, std::int64_t)
{
    writer.write(image);
});
writer.close(); // finishes the file and throws if ffmpeg reported an error
```

`VideoSettings` lets you set the frame rate (`fps`), quality (`crf`), codec, and ffmpeg
program name. A `crf` of 0 is lossless, 18 is usually visually lossless, and 51 is the
lowest quality. Writing an image with the wrong size or without 3 channels throws
`std::invalid_argument`.

**Simulating events.** `sim::EventSimulator` takes gray frames with increasing timestamps and
returns the events a camera would have sent since the previous frame. The first frame only sets
the starting brightness. `video::VideoReader` supplies such frames from a video file:

```cpp
video::VideoReader reader("in.mp4");
sim::EventSimulator simulator(reader.resolution(), sim::SimulatorSettings{.threshold = 0.2});
const auto sink = io::open_sink("out.raw", reader.resolution());

core::Image frame;
std::int64_t index = 0;
while (reader.read(frame))
{
    const std::int64_t t_us = std::llround(static_cast<double>(index++) * 1e6 / reader.fps());
    sink->write(simulator.add_frame(frame, t_us));
}
sink->close();
```

| Setting            | Default | Meaning                                                      |
|--------------------|---------|--------------------------------------------------------------|
| `threshold`        | 0.3     | change in log brightness that triggers an event              |
| `threshold_spread` | 0.05    | standard deviation of the threshold from pixel to pixel      |
| `refractory_us`    | 100     | time a pixel is blind after an event                         |
| `noise_hz`         | 0.1     | random events per pixel and second; `0` turns noise off      |
| `noise_seed`       | 0       | seed for the noise and the thresholds; same seed, same events |

**Time windows.** `render::FrameBuilder` goes through a recording from its first event to its
last and makes one image for each time window:

| Setting     | Meaning                                                             |
|-------------|---------------------------------------------------------------------|
| `window_us` | event time that goes into one frame                                 |
| `step_us`   | time between the starts of consecutive frames; `0` = same as window |

When `step_us < window_us`, the frames overlap, which can make playback smoother. When
`step_us > window_us`, some event time is skipped. A window with no events produces a blank
frame.

**Events must be sorted by timestamp.** `time_slice` and `FrameBuilder` rely on events being
in time order. `FrameBuilder` throws `std::invalid_argument` for unsorted input,
`io::CSVReader` reports the line where it finds a timestamp that goes backwards, and
`io::EVT2Reader` and `io::EVT3Reader` report the two timestamps. Equal timestamps are okay
because a camera can produce several events in the same microsecond.

## CSV format

```text
timestamp,x,y,polarity
100,10,20,1
250,11,20,0
```

- Put one event on each line: `timestamp, x, y, polarity`. Timestamps are integer
  microseconds stored as 64-bit values, so they can be negative.
- Fields are separated by commas, whitespace, or both. Leading spaces and Windows line
  endings are fine.
- Blank lines and lines that do not start with a digit or `-` are skipped. This includes
  headers and `#` comments.
- Polarity is a number from 0 to 1. `1` is ON (brighter) and `0` is OFF (darker), so ordinary
  0/1 files work as they are. Values in between give the strength of the change, for example
  `0.75` for a weaker ON. A polarity outside 0 to 1 throws an error that names the line.
- `x` and `y` must be between 0 and 65535. A malformed data line or an out-of-range
  coordinate throws an error that names the line number.
- If a timestamp goes backwards, the reader reports an error with the line number. It checks
  timestamps across reads too, including when using a small buffer.
- A CSV file does not store the sensor size. Pass it to the reader if you know it:
  `io::CSVReader reader(path, core::Resolution{640, 480});`. Then `resolution()` returns it;
  otherwise it returns `std::nullopt`.

## Prophesee formats

These formats are binary and store only ON or OFF. When writing, a polarity above 0.5 becomes
ON, below 0.5 becomes OFF, and exactly 0.5 is rejected.

|                      | [DAT](https://docs.prophesee.ai/stable/data/file_formats/dat.html) | [RAW with EVT2](https://docs.prophesee.ai/stable/data/encoding_formats/evt2.html) | [RAW with EVT3](https://docs.prophesee.ai/stable/data/encoding_formats/evt3.html) |
|----------------------|---------------------------------|--------------------------------------------|---------------------------|
| Classes              | `io::DATReader`, `io::DATWriter` | `io::EVT2Reader`, `io::EVT2Writer`        | `io::EVT3Reader` (reading only) |
| Size of an event     | 8 bytes                         | 4 bytes, plus 4 whenever the upper time bits change | varies: 2-byte words that store only what has changed |
| Largest `x` and `y`  | 16383                           | 2047                                       | 2047                      |
| Timestamp wraps after | 2^32 µs (about 72 minutes)     | 2^34 µs (about 4 h 46 min)                 | 2^24 µs (about 16.8 s)    |

The readers undo the wrapping, so timestamps keep growing in long recordings. A DAT file has
no other sign of a wrap than a timestamp that goes backwards, so `DATReader` cannot tell a wrap
from events that are out of order.

In EVT3 a time or row applies to all following events until it changes, and one word can hold
up to 12 neighbouring pixels with the same polarity. That saves the most space when many
neighbouring pixels fire at the same time. A recording can start in the middle of the stream, so
`EVT3Reader` skips events until it knows the time and the row.

A `.raw` file can also contain EVT 2.1, which is reported as unsupported. The RAW readers skip
external trigger events.

## Project layout

```text
include/
  core/      Event, Resolution, Image, time_slice, is_time_sorted
  io/        EventSource and EventSink interfaces, read_all, copy_events,
             open_source and open_sink, CSV / DAT / EVT2 readers and writers,
             EVT3 reader, PNG writer
  render/    Renderer (events -> image), FrameBuilder (time windows)
  sim/       EventSimulator (gray frames -> events)
  video/     ProcessPipe (talks to ffmpeg), VideoWriter (frames -> MP4),
             VideoReader (video -> gray frames)
src/         implementations, same structure as include/
examples/    small programs (rendering, converting, video to events, live view) and sample data
tests/       Catch2 unit tests
```



## License

MIT. See [LICENCE](LICENCE).

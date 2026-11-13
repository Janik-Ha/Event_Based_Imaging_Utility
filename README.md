# Event-Based Imaging Utility

A C++20 library for working with data from event cameras (also called DVS or neuromorphic
cameras). It reads event streams, slices them in time, and renders them into images you
can look at. The goal is a small, dependency-free toolkit that turns any event source
(camera recordings, other event formats, ordinary video, hand-made test data) into
any event format or into a video, offline and in real time.

> **Status: early development.** The core types, CSV input, rendering, time windows and
> PNG output work and are tested. Everything under [Roadmap](#roadmap) is planned, not
> built. Interfaces will still change.

## What an event camera produces

A normal camera sends full frames at a fixed rate. An event camera sends one small
message per pixel whenever that pixel's brightness changes, so a still scene produces
almost nothing and a moving edge produces a stream of events with microsecond timing.
Each event here is:

| Field       | Type      | Meaning                                         |
|-------------|-----------|-------------------------------------------------|
| `timestamp` | `int64_t` | microseconds                                    |
| `x`, `y`    | `uint16_t`| pixel position, origin top-left                 |
| `polarity`  | `bool`    | `true` = brighter (ON), `false` = darker (OFF)  |

## Features

| Area      | Available now                                                         |
|-----------|-----------------------------------------------------------------------|
| Input     | CSV reader behind a common `io::EventSource` interface                |
| Time      | `core::time_slice` (binary search), fixed or overlapping time windows |
| Rendering | Events to RGB image, configurable background / ON / OFF colours       |
| Output    | PNG (gray or RGB, no external library)                                |
| Tests     | Catch2 unit tests for every module                                    |

## Requirements

- CMake 3.21 or newer
- A C++20 compiler. Tested with MinGW-w64 GCC 13.2 on Windows 11; MSVC and Linux GCC/Clang
  are expected to work but have not been tested yet.
- [Ninja](https://ninja-build.org/) (recommended, any CMake generator works)
- Internet access on the first configure: the tests download
  [Catch2](https://github.com/catchorg/Catch2) v3.7.1 through CMake `FetchContent`.
- Optional: Python 3, to generate the moving-dot sample data.

The library itself has no third-party dependencies.

## Building

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

To pick the compiler explicitly, for example MinGW on Windows, add
`-DCMAKE_CXX_COMPILER=g++` to the first command. To skip the tests (and the Catch2
download), add `-DEBI_BUILD_TESTS=OFF`.

### Running the tests

```sh
ctest --test-dir build --output-on-failure
```

## Quick start

Build first, then from the repository root:

### 1. Read a CSV file

```sh
./build/ebi_smoke examples/sample.csv
# 3 events
# last: t=400 x=12 y=21 p=1
```

### 2. Generate test data

`make_dot_csv.py` writes a disc moving along a sine path on a
160 × 120 sensor. Pixels the disc moves onto fire ON events, pixels it leaves fire OFF
events, which is how an event camera sees a moving object. A generated copy is already
in `examples/dot.csv`.

```sh
python examples/make_dot_csv.py > examples/dot.csv
```

### 3. Render events into one PNG

```sh
# usage: ebi_render_csv <in.csv> <out.png> <width> <height> [t_begin_us t_end_us]
./build/ebi_render_csv examples/dot.csv all.png 160 120
./build/ebi_render_csv examples/dot.csv window.png 160 120 60000 64000
```

The first image shows the dot's whole path. The second shows 4 ms of it: a ring with a
red leading edge and a blue trailing edge.

### 4. Render a sequence of frames

```sh
# usage: ebi_render_frames <in.csv> <out_dir> <width> <height> <window_us>
./build/ebi_render_frames examples/dot.csv frames 160 120 10000
# 12 frames written to frames
```

Each frame contains `window_us` microseconds of events. Shorter windows give more,
sparser frames; longer windows give fewer frames with motion trails.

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

**Reading events.** Every input format implements `io::EventSource`:

- `read(std::span<core::Event> out)` fills a buffer you own and returns how many events it
  wrote. It may return fewer than you asked for, even zero, without being finished.
- `done()` becomes true once no more events will ever come.

Always loop on `done()`, not on the count. Because you own the buffer, reading allocates
nothing, which matters for real-time use. `io::read_all(source)` does the loop for you
for finite sources such as files.

**Time windows.** `render::FrameBuilder` walks a recording from its first to its last
event and renders one image per window:

| Setting     | Meaning                                                             |
|-------------|---------------------------------------------------------------------|
| `window_us` | event time that goes into one frame                                 |
| `step_us`   | time between the starts of consecutive frames; `0` = same as window |

`step_us < window_us` gives overlapping frames for smoother playback, `step_us > window_us`
skips time. Windows without events give blank frames.

**Events must be sorted by timestamp.** `time_slice` and `FrameBuilder` use binary search
and silently give wrong results on unsorted input. Readers keep the file's order, so make
sure your data is sorted.

## CSV format

```text
timestamp,x,y,polarity
100,10,20,1
250,11,20,0
```

- One event per line: `timestamp, x, y, polarity`. Timestamps are integer microseconds
  (64-bit, may be negative).
- Fields are separated by commas, whitespace, or both. Leading spaces and Windows line
  endings are fine.
- Blank lines and lines that do not start with a digit or `-` (headers, `#` comments) are
  skipped.
- Polarity `> 0` is ON; `0` or negative is OFF.
- `x` and `y` must be between 0 and 65535. A malformed data line or an out-of-range
  coordinate throws an error that names the line number.

## Project layout

```text
include/
  core/      Event, Resolution, Image, time_slice
  io/        EventSource interface, CSV reader, PNG writer
  render/    Renderer (events -> image), FrameBuilder (time windows)
src/         implementations, same structure as include/
examples/    small programs and sample data
tests/       Catch2 unit tests
```

## Roadmap

Roughly in this order:

1. **Video export.** Write frames to MP4 by piping them to ffmpeg. ffmpeg will be an
   optional runtime dependency, not needed to build.
2. **Event formats.** An `EventSink` interface, CSV writer, Prophesee DAT reader and writer,
   and a single `io::open(path)` that picks the reader from the file.
3. **Hand-made events.** Build event streams in code: synthetic shapes and motion with
   known ground truth, for testing.
4. **Video to events.** Decode ordinary video and simulate what an event camera would
   have recorded, with configurable contrast threshold, refractory period and noise.
5. **More formats.** NumPy `.npy`, Prophesee RAW (EVT2/EVT3), HDF5, AEDAT4.
6. **Tools and integrations.** An `ebi` command-line tool (`convert`, `render`, `info`),
   a settings file, a live viewer, real-time streaming from cameras, and Python bindings.

## License

MIT. See [LICENCE](LICENCE).

# pysfml11


A Python binding for the [SFML](https://www.sfml-dev.org) library, based on [pybind11](https://github.com/pybind/pybind11).

## Installation

Starting from version 0.1.0, there are wheels on PyPI for Linux and Windows. They include SFML, so there is nothing else
to install:

```bash
pip install pysfml11
```

### From source

This is needed on macOS, as there are no wheels for it yet. It requires SFML 3 on your machine, a C++17 compiler and Python >= 3.9. SFML is available on conda-forge:

```bash
conda install -c conda-forge "sfml=3" pybind11
```

Then:

```bash
git clone https://github.com/martinRenou/pysfml11
cd pysfml11
pip install .
```

If SFML is not installed with conda, set `PYSFML11_SFML_PREFIX` to the directory where it is installed.

## Usage

```python
import pysfml11 as sf


width = 800
height = 600

# Create your window
window = sf.RenderWindow(sf.VideoMode((width, height)), 'My awesome SFML application!')

clock = sf.Clock()

rectangle = sf.RectangleShape((200, 300))
rectangle.fill_color = sf.Color.Blue
rectangle.position = (width / 2, height / 2)

# Simple rendering loop: poll events/clear/draw/display
while window.is_open():
    while event := window.poll_event():
        if isinstance(event, sf.Event.Closed):
            window.close()
        # Do something with the event (mouse event/keyboard event/resize event...)

    window.clear(sf.Color.White)

    rectangle.rotation = sf.degrees(clock.elapsed_time.as_seconds() * 40)

    window.draw(rectangle)

    window.display()
```

## Examples

The [examples](https://github.com/martinRenou/pysfml11/tree/master/examples) directory contains small scripts:

```bash
pip install ".[examples]"
python examples/sand.py
```

## API differences with SFML

The C++ API is available in Python, except the features that Python already has: threads, strings, and the
registration of C++ sound file factories. `sf::err()` is available through `sf.ErrRedirect`.

There are some API differences:

### camelCase to snake_case

All method/function names are renamed using snake_case.

### Setters/Getters

Those are replaced by properties. The setters without a getter are still methods: `window.set_title('Hello')`.
So for example with the RectangleShape, this C++ code:

```cpp
sf::RectangleShape rectangle;

rectangle.setPosition({10, 20});
sf::Vector2f position = rectangle.getPosition();
```

Becomes the following in Python:
```python
rectangle = sf.RectangleShape()

rectangle.position = (10, 20)  # or sf.Vector2f(10, 20)
position = rectangle.position
```

Tuples and lists are accepted as vectors and colors. A property returns a copy, so `rectangle.position.x = 3` does
not move the rectangle.

### Events

Like in SFML 3, each type of event has its own class. `poll_event` returns `None` when there are no more events.

```python
while event := window.poll_event():
    match event:
        case sf.Event.Closed():
            window.close()
        case sf.Event.KeyPressed(code=sf.Keyboard.Key.Space):
            jump()
        case sf.Event.MouseMoved(position=position):
            print(position.x, position.y)
```

### Namespaces

The namespaces of SFML are classes: `sf.Keyboard.is_key_pressed(sf.Keyboard.Key.W)`,
`sf.Mouse.get_position(window)`...

### Buffers

Pixels, vertices and audio samples can be any object supporting the buffer protocol, like `bytes` or a numpy array.

### C-like functions

C-like functions are made simpler. For example with the InputSoundFile's read method, the samples buffer is the
returned value, and its length is the count of samples actually read.

This C++ code:
```cpp
sf::InputSoundFile file("music.ogg");

std::int16_t samples[1024];
std::uint64_t count = file.read(samples, 1024);
```

Becomes the following in Python:
```python
file = sf.InputSoundFile("music.ogg")

samples = file.read(1024)
count = len(samples)
```

### Subclassing

`sf.Drawable`, `sf.SoundStream`, `sf.SoundRecorder`, `sf.InputStream`... can be extended in Python. A class with two
SFML bases must call both constructors:

```python
class Ship(sf.Drawable, sf.Transformable):
    def __init__(self):
        sf.Drawable.__init__(self)
        sf.Transformable.__init__(self)

    def draw(self, target, states):
        ...
```

## Coming from pysfml11 0.0.x

The bindings moved from SFML 2.5 to SFML 3, see its
[migration guide](https://www.sfml-dev.org/tutorials/3.0/getting-started/migrate/). Mostly:

- `sf.VideoMode((width, height))` instead of `sf.VideoMode(width, height)`;
- `event = window.poll_event()` instead of `window.poll_event(event)`, and `isinstance(event, sf.Event.Closed)`
  instead of `event.type == sf.Event.Closed`;
- angles are `sf.degrees(45)` or `sf.radians(0.8)`;
- `sf.Text(font, 'Hello')` instead of `sf.Text('Hello', font)`;
- `sf.Font(path)` instead of `load_from_file`.

## License

`pysfml11` is provided under a BSD-style license that can be found in the LICENSE
file. By using, distributing, or contributing to this project, you agree to the
terms and conditions of this license.

The wheels also include SFML and other libraries, which have their own licenses. They are listed in the
[licenses](https://github.com/martinRenou/pysfml11/tree/master/licenses) directory.

Portions of this software are copyright © 2023 The FreeType Project (www.freetype.org). All rights reserved.

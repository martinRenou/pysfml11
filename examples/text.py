"""Simple example of rotating Text."""
import pathlib
from pysfml11 import (
    Clock, degrees,
    VideoMode, Event, Color, RenderWindow,
    Text, Font
)


FONT = (
    pathlib.Path(__file__).parent / 'resources' / 'Manrope-ExtraLight.ttf'
    ).resolve()

width = 800
height = 600

mode = VideoMode((width, height))

window = RenderWindow(mode, 'My awesome SFML application!')

clock = Clock()

font = Font(FONT)

text = Text(font, 'Hello World!')
text.fill_color = Color.Blue
text.position = (width / 2, height / 2)


while window.is_open():
    while event := window.poll_event():
        if isinstance(event, Event.Closed):
            window.close()

    window.clear(Color.White)

    elapsed = clock.elapsed_time.as_seconds() * 40
    text.rotation = degrees(elapsed)

    window.draw(text)

    window.display()

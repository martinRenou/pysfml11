"""Simple example of a rotating Rectangle."""
from pysfml11 import (
    Clock, degrees,
    VideoMode, Event, Color, RenderWindow,
    RectangleShape
)


width = 800
height = 600

mode = VideoMode((width, height))

window = RenderWindow(mode, 'My awesome SFML application!')

clock = Clock()

rectangle = RectangleShape((200, 300))
rectangle.fill_color = Color.Blue
rectangle.position = (width / 2, height / 2)


while window.is_open():
    while event := window.poll_event():
        if isinstance(event, Event.Closed):
            window.close()

    window.clear(Color.White)

    elapsed = clock.elapsed_time.as_seconds() * 40
    rectangle.rotation = degrees(elapsed)

    window.draw(rectangle)

    window.display()

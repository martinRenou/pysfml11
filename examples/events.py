"""Dumps the events in the console."""
import pysfml11 as sf


width = 800
height = 600

window = sf.RenderWindow(sf.VideoMode((width, height)), 'My awesome SFML application!')


while window.is_open():
    while event := window.poll_event():
        # Each type of event has its own class, with its own attributes
        print(event)

        if isinstance(event, sf.Event.TextEntered):
            print('which is:', chr(event.unicode))

        if isinstance(event, sf.Event.Closed):
            window.close()

    window.clear(sf.Color.White)

    window.display()

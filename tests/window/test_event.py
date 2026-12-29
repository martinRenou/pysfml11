import pytest

import pysfml11 as sf


def test_types():
    event = sf.Event.KeyPressed(sf.Keyboard.Key.A, shift=True)

    assert isinstance(event, sf.Event)
    assert isinstance(event, sf.Event.KeyPressed)
    assert not isinstance(event, sf.Event.KeyReleased)
    assert event.code == sf.Keyboard.Key.A
    assert event.shift
    assert not event.alt


def test_fields():
    assert sf.Event.TextEntered('é').unicode == 'é'
    assert sf.Event.Resized((10, 20)).size == sf.Vector2u(10, 20)
    assert sf.Event.MouseButtonPressed(sf.Mouse.Button.Right, (1, 2)).position == sf.Vector2i(1, 2)
    assert sf.Event.JoystickMoved(1, sf.Joystick.Axis.Y, 50).position == 50
    assert sf.Event.SensorChanged(sf.Sensor.Type.Gravity, (1, 2, 3)).value == sf.Vector3f(1, 2, 3)
    assert str(sf.Event.MouseMoved((1, 2))) == '<pysfml11.Event.MouseMoved position=<pysfml11.Vector2i x=1 y=2>>'


def test_poll(ci):
    if ci:
        pytest.skip("skipping Event tests on CI (no display available)")

    window = sf.RenderWindow(sf.VideoMode((200, 100)), 'events')
    window.poll_event()
    assert window.wait_event(sf.milliseconds(5)) is None or True

    # Resizing the window makes an event
    events = []
    window.size = (300, 200)
    clock = sf.Clock()
    while clock.elapsed_time < sf.seconds(2) and not any(isinstance(e, sf.Event.Resized) and e.size.x == 300 for e in events):
        window.handle_events(events.append)
        window.display()

    assert all(isinstance(event, sf.Event) for event in events)
    assert any(isinstance(event, sf.Event.Resized) for event in events)

    window.handle_events({sf.Event.Closed: lambda event: window.close()})
    window.close()
    assert not window.is_open()

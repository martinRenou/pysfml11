import pytest

from pysfml11 import (
    Context, ContextSettings, Cursor, State, Style, Vector2i, VideoMode, Window, WindowBase
)


def test_open_close(ci):
    if ci:
        pytest.skip("skipping Window tests on CI (no display available)")

    window = Window()

    assert not window.is_open()

    window.close()


def test_position(ci):
    if ci:
        pytest.skip("skipping Window tests on CI (no display available)")

    window = Window()

    assert isinstance(window.position, Vector2i)

    position = Vector2i(50, 70)

    window.position = position

    window.close()


def test_create(ci):
    if ci:
        pytest.skip("skipping Window tests on CI (no display available)")

    window = Window(VideoMode((200, 100)), 'Ça marche 😀', Style.Titlebar | Style.Close, settings=ContextSettings(depth_bits=24))

    assert window.is_open()
    assert window.settings.depth_bits >= 24
    assert window.native_handle
    assert window.set_active()
    assert Context.get_function('glClear')

    window.set_minimum_size((50, 50))
    window.set_minimum_size(None)
    window.set_icon((2, 2), bytes(16))
    window.set_mouse_cursor(Cursor(Cursor.Type.Hand))
    with pytest.raises(ValueError):
        window.set_icon((2, 2), bytes(15))

    window.create(VideoMode((100, 100)), 'again', State.Windowed)
    assert window.is_open()
    window.close()

    base = WindowBase(VideoMode((100, 100)), 'no OpenGL')
    assert base.is_open()

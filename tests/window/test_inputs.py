import pytest

import pysfml11 as sf


def test_keyboard(ci):
    if ci:
        pytest.skip("skipping Keyboard tests on CI (no display available)")

    assert not sf.Keyboard.is_key_pressed(sf.Keyboard.Key.F13)
    assert not sf.Keyboard.is_key_pressed(sf.Keyboard.Scan.F13)

    code = sf.Keyboard.delocalize(sf.Keyboard.Key.Enter)
    assert code == sf.Keyboard.Scan.Enter
    assert sf.Keyboard.localize(code) == sf.Keyboard.Key.Enter
    assert isinstance(sf.Keyboard.get_description(code), str)


def test_enums():
    # Every key and scan code is bound
    assert len(sf.Keyboard.Key.__members__) == sf.Keyboard.KeyCount + 1
    assert len(sf.Keyboard.Scan.__members__) == sf.Keyboard.ScancodeCount + 1
    assert len(sf.Joystick.Axis.__members__) == sf.Joystick.AxisCount
    assert len(sf.Mouse.Button.__members__) == sf.Mouse.ButtonCount
    assert len(sf.Sensor.Type.__members__) == sf.Sensor.Count


def test_joystick():
    sf.Joystick.update()

    for joystick in range(sf.Joystick.Count):
        if not sf.Joystick.is_connected(joystick):
            assert sf.Joystick.get_button_count(joystick) == 0
            assert sf.Joystick.get_axis_position(joystick, sf.Joystick.Axis.X) == 0
            assert not sf.Joystick.is_button_pressed(joystick, 0)
        assert isinstance(sf.Joystick.get_identification(joystick).name, str)

    with pytest.raises(IndexError):
        sf.Joystick.is_connected(sf.Joystick.Count)


def test_others(ci):
    if ci:
        pytest.skip("skipping inputs tests on CI (no display available)")

    assert not sf.Touch.is_down(0)
    assert isinstance(sf.Touch.get_position(0), sf.Vector2i)
    assert isinstance(sf.Sensor.is_available(sf.Sensor.Type.Gravity), bool)
    assert isinstance(sf.Vulkan.is_available(), bool)

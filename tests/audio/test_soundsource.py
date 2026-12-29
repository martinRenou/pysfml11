import pytest

from pysfml11 import degrees, Vector3f, Sound, SoundBuffer, SoundSource


def test_construction():
    sound = Sound(SoundBuffer())

    assert isinstance(sound, SoundSource)
    assert isinstance(sound, Sound)


def test_pitch():
    sound = Sound(SoundBuffer())

    assert type(sound.pitch) is float
    sound.pitch = 2


def test_volume():
    sound = Sound(SoundBuffer())

    assert type(sound.volume) is float
    sound.volume = 80


def test_position():
    sound = Sound(SoundBuffer())

    assert type(sound.position) is Vector3f
    sound.position = Vector3f(1, 2, 4)


def test_relative_to_listener():
    sound = Sound(SoundBuffer())

    assert type(sound.relative_to_listener) is bool
    sound.relative_to_listener = True


def test_min_distance():
    sound = Sound(SoundBuffer())

    assert type(sound.min_distance) is float
    sound.min_distance = 2


def test_attenuation():
    sound = Sound(SoundBuffer())

    assert type(sound.attenuation) is float
    sound.attenuation = 2


def test_status():
    sound = Sound(SoundBuffer())

    assert sound.status == SoundSource.Status.Stopped


@pytest.mark.parametrize('name, value', [
    ('pan', 0.5), ('spatialization_enabled', False), ('direction', Vector3f(1, 0, 0)), ('velocity', Vector3f(1, 2, 3)),
    ('doppler_factor', 0.5), ('directional_attenuation_factor', 0.5), ('max_distance', 50.), ('min_gain', 0.25), ('max_gain', 0.5),
])
def test_spatialization(name, value):
    sound = Sound(SoundBuffer())

    setattr(sound, name, value)
    assert getattr(sound, name) == value


def test_cone():
    sound = Sound(SoundBuffer())

    sound.cone = SoundSource.Cone(degrees(30), degrees(60), 0.5)
    assert abs(sound.cone.inner_angle.as_degrees() - 30) < 0.01
    assert sound.cone.outer_gain == 0.5

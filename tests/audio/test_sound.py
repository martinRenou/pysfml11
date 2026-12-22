import gc
import pathlib

import pytest

from pysfml11 import (
    Time, seconds, sleep, Exception, PlaybackDevice, Sound, SoundBuffer
)


CANARY = pathlib.Path(__file__).parents[1] / 'resources' / 'canary.wav'


def test_buffer():
    with pytest.raises(TypeError):
        Sound()
    with pytest.raises(Exception):
        SoundBuffer('this_file_does_not_exist.ogg')

    sound = Sound(SoundBuffer())
    sound_buffer = SoundBuffer(CANARY)

    sound.buffer = sound_buffer
    assert sound.buffer is sound_buffer

    # The sound keeps its buffer alive
    del sound_buffer
    gc.collect()
    assert sound.buffer.sample_count == 63460


def test_looping():
    sound = Sound(SoundBuffer(CANARY))

    assert sound.looping is False
    sound.looping = True
    if not PlaybackDevice.get_device():
        pytest.skip('no audio device')  # SFML ignores it, then
    assert sound.looping is True


def test_playing_offset():
    sound = Sound(SoundBuffer(CANARY))

    assert isinstance(sound.playing_offset, Time)
    assert sound.playing_offset.as_seconds() == 0

    sound.looping = True
    sound.volume = 0
    sound.play()
    sound.playing_offset = seconds(0.5)
    assert type(sound.playing_offset) is Time
    sound.stop()


def test_effect_processor():
    calls = []

    def half(input, output, channel_count):
        calls.append((len(input), len(output), channel_count))
        n = min(len(input), len(output))
        for i in range(n):
            output[i] = input[i] * 0.5
        return n // channel_count, n // channel_count

    sound = Sound(SoundBuffer(CANARY))
    sound.volume = 0
    sound.set_effect_processor(half)
    sound.play()
    for _ in range(50):
        sleep(seconds(0.02))
        if calls:
            break
    sound.stop()
    sound.set_effect_processor(None)

    if not calls:
        pytest.skip('no audio device')

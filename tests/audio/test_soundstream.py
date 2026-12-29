import array
import math
import pathlib
import subprocess
import sys
import time

import pytest

import pysfml11 as sf


RESOURCES = pathlib.Path(__file__).parents[1] / 'resources'


class Sine(sf.SoundStream):
    """A 440 Hz tone."""

    def __init__(self, chunks=10**9):
        super().__init__()
        self.t = 0
        self.chunks = chunks
        self.calls = 0
        self.initialize(1, 44100)

    def on_get_data(self):
        self.calls += 1
        if self.calls > self.chunks:
            return None
        samples = array.array('h', (int(3000 * math.sin(2 * math.pi * 440 * (self.t + i) / 44100)) for i in range(2048)))
        self.t += len(samples)
        return samples

    def on_seek(self, offset):
        self.t = int(offset.as_seconds() * 44100)


def wait(condition, timeout=2.0):
    end = time.time() + timeout
    while not condition() and time.time() < end:
        time.sleep(0.01)
    return condition()


def test_python_stream():
    stream = Sine()
    stream.volume = 0
    assert stream.channel_count == 1
    assert stream.sample_rate == 44100
    assert stream.channel_map == [sf.SoundChannel.Mono]

    stream.play()
    if not wait(lambda: stream.calls > 3):
        pytest.skip('no audio device')
    # Neither of these may deadlock with the audio thread
    for _ in range(20):
        stream.playing_offset = sf.seconds(0.1)
        stream.pause()
        stream.play()
    stream.stop()
    assert stream.status == sf.SoundSource.Status.Stopped
    del stream

    playing = Sine()
    playing.volume = 0
    playing.play()
    del playing   # destroyed while playing


def test_exit_while_playing():
    """The interpreter exits properly when a Python stream still plays."""
    code = 'import sys; sys.path.insert(0, {!r}); from test_soundstream import Sine; s = Sine(); s.volume = 0; s.play(); print("ok")'
    result = subprocess.run([sys.executable, '-c', code.format(str(pathlib.Path(__file__).parent))],
                            capture_output=True, text=True, timeout=20)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == 'ok'


def test_music_sources():
    data = (RESOURCES / 'orchestral.ogg').read_bytes()
    from_memory = sf.Music(data)
    from_stream = sf.Music(sf.MemoryInputStream(data))
    from_file = sf.Music(RESOURCES / 'orchestral.ogg')
    assert from_memory.duration == from_stream.duration == from_file.duration

    from_file.loop_points = sf.Music.TimeSpan(sf.seconds(0.1), sf.seconds(0.2))
    assert abs(from_file.loop_points.length.as_seconds() - 0.2) < 0.01

    with pytest.raises(sf.Exception):
        sf.Music('this_file_does_not_exist.ogg')


def test_sound_file_factory(tmp_path):
    stream = sf.FileInputStream(RESOURCES / 'canary.wav')
    reader = sf.SoundFileFactory.create_reader_from_stream(stream)
    stream.seek(0)
    info = reader.open(stream)
    assert (info.sample_count, info.channel_count, info.sample_rate) == (63460, 1, 11025)
    samples = reader.read(1000)
    assert len(samples) == 1000

    writer = sf.SoundFileFactory.create_writer_from_filename(tmp_path / 'out.wav')
    assert writer.open(tmp_path / 'out.wav', 11025, 1)
    writer.write(samples)
    del writer
    assert sf.SoundBuffer(tmp_path / 'out.wav').samples == samples


def test_samples_buffers():
    samples = array.array('h', [0, 1, -1, 300])
    buffer = sf.SoundBuffer(samples, 2, 44100)
    assert buffer.samples == [0, 1, -1, 300]
    assert buffer.to_bytes() == samples.tobytes()
    assert buffer.channel_map == [sf.SoundChannel.FrontLeft, sf.SoundChannel.FrontRight]


def test_recorder():
    assert isinstance(sf.SoundRecorder.is_available(), bool)
    assert isinstance(sf.SoundRecorder.get_available_devices(), list)

    class Recorder(sf.SoundRecorder):
        def on_process_samples(self, samples):
            return True

    assert Recorder().channel_count == 1
    assert sf.SoundBufferRecorder().buffer.sample_count == 0


def test_devices():
    assert isinstance(sf.PlaybackDevice.get_available_devices(), list)
    assert sf.PlaybackDevice.get_default_device() is None or isinstance(sf.PlaybackDevice.get_default_device(), str)

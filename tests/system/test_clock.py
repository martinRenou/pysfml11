from datetime import timedelta

from pysfml11 import Clock, Time, sleep, seconds


def test_construction():
    clock = Clock()

    assert isinstance(clock.elapsed_time, Time)
    assert isinstance(clock.restart(), Time)


def test_elapsed_time():
    clock = Clock()

    sleep(seconds(1))

    assert clock.elapsed_time.as_seconds() >= 1


def test_stop():
    clock = Clock()
    assert clock.is_running()

    clock.stop()
    assert not clock.is_running()
    elapsed = clock.elapsed_time
    sleep(seconds(0.01))
    assert clock.elapsed_time == elapsed

    clock.start()
    assert clock.is_running()
    clock.reset()
    assert not clock.is_running()
    assert clock.elapsed_time == Time.zero


def test_timedelta():
    assert seconds(1.5).to_duration() == timedelta(seconds=1.5)
    assert Time(timedelta(milliseconds=20)).as_milliseconds() == 20

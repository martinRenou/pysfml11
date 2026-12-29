import math

import pytest

from pysfml11 import IntRect, FloatRect, Vector2i


def test_construction():
    rect = IntRect((0, 20), (200, 255))

    assert rect.position == Vector2i(0, 20)
    assert rect.size == Vector2i(200, 255)

    with pytest.raises(TypeError):
        IntRect((0.2, 20), (200, 255))

    with pytest.raises(TypeError):
        IntRect(('Hey', 20), (200, 255))

    rect = IntRect(position=Vector2i(20, 21))

    assert rect.position == Vector2i(20, 21)
    assert rect.size == Vector2i()

    rect = FloatRect((0, 20.2), (200.5, 255.5))

    assert math.isclose(rect.position.y, 20.2, rel_tol=0.01)
    assert rect.size.x == 200.5
    assert rect.center.x == 100.25


def test_contains():
    r1 = IntRect((0, 0), (20, 5))
    r2 = IntRect((4, 2), (18, 10))

    assert r1.contains((3, 1))
    assert not r2.contains(Vector2i(3, 1))


def test_find_intersection():
    r1 = IntRect((0, 0), (20, 5))
    r2 = IntRect((4, 2), (18, 10))

    assert r1.find_intersection(r2) == IntRect((4, 2), (16, 3))
    assert r1.find_intersection(IntRect((30, 30), (1, 1))) is None


def test_operator():
    r1 = IntRect((0, 0), (20, 5))
    r2 = IntRect((0, 0), (20, 5))

    assert r1 == r2

    r2.position.x = 3

    assert r1 != r2


def test_repr():
    assert str(IntRect((0, 0), (20, 5))) == '<pysfml11.IntRect position=(0, 0) size=(20, 5)>'
    assert str(FloatRect((0, 0), (20, 5))) == '<pysfml11.FloatRect position=(0, 0) size=(20, 5)>'

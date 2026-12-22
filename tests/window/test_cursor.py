import pytest

from pysfml11 import Vector2u, Cursor


def test_construction_system(ci):
    if ci:
        pytest.skip("skipping Cursor tests on CI (no display available)")

    assert isinstance(Cursor(Cursor.Type.Hand), Cursor)
    assert isinstance(Cursor.create_from_system(Cursor.Type.Hand), Cursor)


def test_construction_pixels(ci):
    if ci:
        pytest.skip("skipping Cursor tests on CI (no display available)")

    pixels = [
        0, 255, 255, 255, 125, 125, 125, 255,
        255, 255, 0, 255, 200, 200, 200, 255,
    ]
    size = Vector2u(2, 2)
    hotspot = Vector2u(0, 1)

    assert isinstance(Cursor(pixels, size, hotspot), Cursor)
    assert isinstance(Cursor.create_from_pixels(bytes(pixels), size, hotspot), Cursor)

    with pytest.raises(ValueError):
        Cursor(pixels[:-1], size, hotspot)

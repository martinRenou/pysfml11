import math

from pysfml11 import Angle, Vector2f, degrees, radians


def test_angle():
    assert Angle() == Angle.zero
    assert math.isclose(degrees(180).as_radians(), math.pi, rel_tol=1e-6)
    assert math.isclose(radians(math.pi).as_degrees(), 180, rel_tol=1e-6)
    assert degrees(20) < degrees(30)
    assert degrees(20) * 2 / degrees(10) == 4
    assert math.isclose(degrees(350).wrap_signed().as_degrees(), -10, rel_tol=1e-4)
    assert math.isclose(degrees(-10).wrap_unsigned().as_degrees(), 350, rel_tol=1e-4)
    assert str(degrees(90)) == '<pysfml11.Angle degrees=90>'


def test_vectors():
    assert math.isclose(Vector2f(1, 0).angle_to((0, 1)).as_degrees(), 90, rel_tol=1e-5)
    assert math.isclose(Vector2f(2, degrees(90)).y, 2, rel_tol=1e-5)
    assert math.isclose(Vector2f(1, 0).rotated_by(degrees(90)).y, 1, rel_tol=1e-5)

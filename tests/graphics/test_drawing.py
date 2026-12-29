import array
import gc
import struct

import pytest

import pysfml11 as sf


@pytest.fixture
def target(ci):
    if ci:
        pytest.skip("skipping drawing tests on CI (no display available)")
    target = sf.RenderTexture((64, 64), sf.ContextSettings(stencil_bits=8))
    target.clear(sf.Color.Black)
    return target


def pixel(target, x, y):
    target.display()
    return target.texture.copy_to_image().get_pixel((x, y))


def square(size, color):
    return [sf.Vertex(p, color) for p in ((0, 0), (size, 0), (0, size), (size, size))]


def test_shape(target):
    shape = sf.RectangleShape((10, 10))
    shape.fill_color = (255, 0, 0)
    shape.position = (20, 20)
    target.draw(shape)

    assert pixel(target, 25, 25) == sf.Color.Red
    assert pixel(target, 35, 35) == sf.Color.Black


def test_blend_modes(target):
    target.clear(sf.Color.Green)
    shape = sf.RectangleShape((10, 10))
    shape.fill_color = sf.Color.Red
    target.draw(shape, sf.BlendAdd)
    assert pixel(target, 5, 5) == sf.Color.Yellow

    target.draw(shape, sf.RenderStates(blend_mode=sf.BlendMultiply))
    assert pixel(target, 5, 5) == sf.Color.Red


def test_states(target):
    states = sf.RenderStates()
    states.transform.translate((30, 0))
    states.blend_mode = sf.BlendNone
    target.draw(square(10, sf.Color.Blue), sf.TriangleStrip, states)
    assert pixel(target, 35, 5) == sf.Color.Blue
    assert pixel(target, 5, 5) == sf.Color.Black

    texture = sf.Texture(sf.Image((2, 2), sf.Color.Cyan))
    states.texture = texture
    assert states.texture is texture
    del texture
    gc.collect()
    target.draw(square(10, sf.Color.White), sf.TriangleStrip, states)
    assert pixel(target, 35, 5) == sf.Color.Cyan


def test_stencil(target):
    target.clear(sf.Color.Black, 0)
    write = sf.StencilMode(sf.StencilComparison.Always, sf.StencilUpdateOperation.Replace, 1, 0xff, True)
    target.draw(square(10, sf.Color.White), sf.TriangleStrip, write)
    assert pixel(target, 5, 5) == sf.Color.Black

    test = sf.StencilMode(sf.StencilComparison.Equal, sf.StencilUpdateOperation.Keep, 1, 0xff)
    target.draw(square(30, sf.Color.Red), sf.TriangleStrip, test)
    assert pixel(target, 5, 5) == sf.Color.Red
    assert pixel(target, 20, 20) == sf.Color.Black


def test_vertices(target):
    vertices = sf.VertexArray(sf.TriangleStrip, square(10, sf.Color.Red))
    assert len(vertices) == 4
    assert vertices[-1].position == sf.Vector2f(10, 10)
    with pytest.raises(IndexError):
        vertices[4]
    target.draw(vertices)
    assert pixel(target, 5, 5) == sf.Color.Red

    data = b''.join(struct.pack('ff4Bff', x, y, 0, 0, 255, 255, 0, 0) for x, y in ((20, 0), (30, 0), (20, 10), (30, 10)))
    assert sf.VertexArray(sf.TriangleStrip, data).to_bytes() == data
    target.draw(data, sf.TriangleStrip)
    assert pixel(target, 25, 5) == sf.Color.Blue

    buffer = sf.VertexBuffer(sf.TriangleStrip, sf.VertexBuffer.Static)
    assert buffer.create(4)
    assert buffer.update(array.array('B', data))
    target.clear()
    target.draw(buffer, 0, 4)
    assert pixel(target, 25, 5) == sf.Color.Blue

    with pytest.raises(ValueError):
        target.draw(data[:-1], sf.TriangleStrip)


def test_sprite(target):
    sprite = sf.Sprite(sf.Texture(sf.Image((8, 8), sf.Color.Magenta)))   # keeps its texture alive
    gc.collect()
    sprite.origin = (4, 4)
    sprite.position = (32, 32)
    assert sprite.scale == sf.Vector2f(1, 1)
    target.draw(sprite)
    assert pixel(target, 32, 32) == sf.Color.Magenta

    other = sf.Texture(sf.Image((16, 16), sf.Color.Green))
    sprite.set_texture(other, True)
    assert sprite.texture is other
    assert sprite.texture_rect.size.x == 16


def test_view(target):
    view = target.view
    view.center = (100, 100)
    assert target.view.center == sf.Vector2f(32, 32)   # it was a copy
    target.view = view
    assert target.view.center == sf.Vector2f(100, 100)
    assert target.map_pixel_to_coords((32, 32)) == sf.Vector2f(100, 100)
    assert target.map_coords_to_pixel((100, 100)) == sf.Vector2i(32, 32)
    assert target.get_viewport(view) == sf.IntRect((0, 0), (64, 64))
    target.view = target.default_view


def test_python_drawable(target):
    class Square(sf.Drawable, sf.Transformable):
        def __init__(self):
            sf.Drawable.__init__(self)
            sf.Transformable.__init__(self)

        def draw(self, target, states):
            assert isinstance(target, sf.RenderTexture)
            states.transform *= self.transform
            target.draw(square(5, sf.Color.Yellow), sf.TriangleStrip, states)

    drawable = Square()
    drawable.position = (40, 40)
    target.draw(drawable)
    assert pixel(target, 42, 42) == sf.Color.Yellow

    class Broken(sf.Drawable):
        def draw(self, target, states):
            raise KeyError('oops')

    with pytest.raises(KeyError):
        target.draw(Broken())


def test_python_shape(target):
    class Triangle(sf.Shape):
        def __init__(self):
            super().__init__()
            self.update()

        def get_point_count(self):
            return 3

        def get_point(self, index):
            return sf.Vector2f(*((0, 0), (20, 0), (0, 20))[index])

    triangle = Triangle()
    triangle.fill_color = sf.Color.Red
    assert triangle.point_count == 3
    target.draw(triangle)
    assert pixel(target, 5, 5) == sf.Color.Red


def test_shader(target):
    shader = sf.Shader.from_memory('uniform vec4 color; void main() { gl_FragColor = color; }', sf.Shader.Fragment)
    shader.set_uniform('color', sf.Glsl.Vec4(sf.Color.Cyan))
    target.draw(sf.RectangleShape((10, 10)), shader)
    assert pixel(target, 5, 5) == sf.Color.Cyan


def test_image_pixels():
    image = sf.Image((2, 1), bytes([1, 2, 3, 4, 5, 6, 7, 8]))
    assert image.get_pixel((1, 0)) == sf.Color(5, 6, 7, 8)
    assert image.pixels == bytes([1, 2, 3, 4, 5, 6, 7, 8])
    assert sf.Image(image.save_to_memory('png')).pixels == image.pixels
    assert sf.Image((1, 1), [1, 2, 3, 4]).get_pixel((0, 0)) == sf.Color(1, 2, 3, 4)
    assert sf.Image((1, 1), (255, 0, 0)).get_pixel((0, 0)) == sf.Color.Red
    with pytest.raises(IndexError):
        image.get_pixel((2, 0))


def test_transform_chain():
    transform = sf.Transform()
    assert transform.translate((1, 2)).scale((2, 2)) is transform
    assert transform * sf.Vector2f(1, 1) == sf.Vector2f(3, 4)
    assert sf.Transform.identity == sf.Transform()

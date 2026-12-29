import gc
import pathlib

import pytest

import pysfml11 as sf


FONT = pathlib.Path(__file__).parents[2] / 'examples' / 'resources' / 'Manrope-ExtraLight.ttf'


def test_construction():
    font = sf.Font()

    sf.Text(font)
    sf.Text(font, 'Hello World!')
    sf.Text(font, 'Hello World!', 12)


def test_properties():
    text = sf.Text(sf.Font(), 'Hello World!', 12)

    assert text.string == 'Hello World!'
    text.string = 'Coucou ! Ça va ? 😀'
    assert text.string == 'Coucou ! Ça va ? 😀'

    assert sf.Text(sf.Font()).character_size == 30
    assert text.character_size == 12
    text.character_size = 3
    assert text.character_size == 3

    assert text.style == sf.Text.Regular
    text.style = sf.Text.Italic
    assert text.style == sf.Text.Italic
    text.style = sf.Text.Italic | sf.Text.Bold


def test_font():
    with pytest.raises(sf.Exception):
        sf.Font('this_file_does_not_exist.ttf')
    assert not sf.Font().open_from_file('this_file_does_not_exist.ttf')

    font = sf.Font(FONT)
    assert font.info.family.startswith('Manrope')
    assert font.has_glyph('a')
    assert not font.has_glyph('語')
    assert font.get_line_spacing(30) > 0

    # The font must stay alive as long as the text, and its data as long as the font
    memory = sf.Font()
    assert memory.open_from_memory(FONT.read_bytes())
    text = sf.Text(sf.Font(FONT))
    text.font = memory
    del memory
    gc.collect()
    assert text.font.info.family == font.info.family


def test_bounds(ci):
    if ci:
        pytest.skip("skipping Text.local_bounds tests on CI (no display available)")

    text = sf.Text(sf.Font(FONT), 'Hello')
    assert text.local_bounds.size.x > 10
    assert text.find_character_pos(2).x > text.find_character_pos(1).x

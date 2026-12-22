import io
import pathlib

import pytest

import pysfml11 as sf


RESOURCES = pathlib.Path(__file__).parents[1] / 'resources'


class PythonStream(sf.InputStream):
    def __init__(self, data):
        super().__init__()
        self.file = io.BytesIO(data)

    def read(self, size):
        return self.file.read(size)

    def seek(self, position):
        return self.file.seek(position)

    def tell(self):
        return self.file.tell()

    def get_size(self):
        return len(self.file.getvalue())


def streams():
    path = RESOURCES / 'saxo.jpg'
    return [sf.FileInputStream(path), sf.MemoryInputStream(path.read_bytes()), PythonStream(path.read_bytes())]


@pytest.mark.parametrize('stream', streams())
def test_stream(stream):
    data = (RESOURCES / 'saxo.jpg').read_bytes()

    assert stream.get_size() == len(data)
    assert stream.read(10) == data[:10]
    assert stream.tell() == 10
    assert stream.seek(20) == 20
    assert stream.read(len(data)) == data[20:]
    stream.seek(0)

    image = sf.Image()
    assert image.load_from_stream(stream)
    assert image.size == sf.Vector2u(562, 422)


def test_missing_file():
    with pytest.raises(sf.Exception):
        sf.FileInputStream('this_file_does_not_exist')
    assert not sf.FileInputStream().open('this_file_does_not_exist')


def test_err_redirect(capsys):
    with sf.ErrRedirect():
        assert not sf.Image().load_from_file('this_file_does_not_exist')
    assert 'this_file_does_not_exist' in capsys.readouterr().err

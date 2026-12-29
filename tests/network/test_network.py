"""Everything here stays on the local host."""
import http.server
import threading
import zlib

import pytest

import pysfml11 as sf


Done = sf.Socket.Status.Done


def test_ip_address():
    address = sf.IpAddress(127, 0, 0, 1)
    assert address == sf.IpAddress.LocalHost
    assert str(address) == '127.0.0.1'
    assert sf.IpAddress(address.to_integer()) == address
    assert sf.IpAddress.resolve('127.0.0.1') == address
    assert sf.IpAddress.resolve('') is None
    assert len({address, sf.IpAddress.LocalHost}) == 1


def test_packet():
    packet = sf.Packet()
    packet.write_int32(-5).write_string('été').write_double(0.5).write_bool(True).write_uint64(2**63).write_bytes(b'\0\xff')

    assert packet.read_int32() == -5
    assert packet.read_string() == 'été'
    assert packet.read_double() == 0.5
    assert packet.read_bool() is True
    assert packet.read_uint64() == 2**63
    assert packet.read_bytes() == b'\0\xff'
    assert packet.end_of_packet()
    assert packet

    with pytest.raises(ValueError):
        packet.read_int8()
    assert not packet


@pytest.fixture
def connection():
    listener = sf.TcpListener()
    assert listener.listen(sf.Socket.AnyPort, sf.IpAddress.LocalHost) == Done
    client, server = sf.TcpSocket(), sf.TcpSocket()
    assert client.connect(sf.IpAddress.LocalHost, listener.local_port, sf.seconds(2)) == Done
    assert listener.accept(server) == Done
    return client, server


def test_tcp(connection):
    client, server = connection
    assert client.remote_address == sf.IpAddress.LocalHost
    assert client.send(b'hello') == (Done, 5)

    selector = sf.SocketSelector()
    selector.add(server)
    assert selector.wait(sf.seconds(2))
    assert selector.is_ready(server)
    assert server.receive(100) == (Done, b'hello')

    client.disconnect()
    assert server.receive(100) == (sf.Socket.Status.Disconnected, b'')


def test_python_packet(connection):
    class Compressed(sf.Packet):
        def on_send(self):
            return zlib.compress(self.data)

        def on_receive(self, data):
            self.append(zlib.decompress(data))

    client, server = connection
    sent, received = Compressed(), Compressed()
    sent.write_string('a' * 1000)
    assert client.send(sent) == Done
    assert server.receive(received) == Done
    assert received.read_string() == 'a' * 1000


def test_udp():
    a, b = sf.UdpSocket(), sf.UdpSocket()
    assert a.bind(sf.Socket.AnyPort, sf.IpAddress.LocalHost) == Done
    assert b.bind(sf.Socket.AnyPort, sf.IpAddress.LocalHost) == Done
    assert a.send(b'hi', sf.IpAddress.LocalHost, b.local_port) == Done
    assert b.receive(10) == (Done, b'hi', sf.IpAddress.LocalHost, a.local_port)

    a.blocking = False
    assert a.receive(10)[0] == sf.Socket.Status.NotReady


def test_http():
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            self.send_response(200)
            self.send_header('Content-Length', '3')
            self.send_header('X-Test', self.headers['X-Test'])
            self.end_headers()
            self.wfile.write(b'\xff\x00!')

        def log_message(self, *args):
            pass

    server = http.server.HTTPServer(('127.0.0.1', 0), Handler)
    thread = threading.Thread(target=server.handle_request)
    thread.start()
    request = sf.Http.Request('/')
    request.set_field('X-Test', 'yes')
    response = sf.Http('127.0.0.1', server.server_port).send_request(request, sf.seconds(5))
    thread.join()
    server.server_close()

    assert response.status == sf.Http.Response.Status.Ok
    assert response.get_field('X-Test') == 'yes'
    assert response.body == b'\xff\x00!'


def test_ftp():
    ftp = sf.Ftp()
    listener = sf.TcpListener()   # a free port, where nobody listens once closed
    listener.listen(sf.Socket.AnyPort, sf.IpAddress.LocalHost)
    port = listener.local_port
    listener.close()

    response = ftp.connect(sf.IpAddress.LocalHost, port, sf.seconds(1))
    assert not response.is_ok()
    assert response.status == sf.Ftp.Response.Status.ConnectionFailed

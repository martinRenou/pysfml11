#include "pysfml11.hpp"

#include <memory>

namespace
{
// Packets implemented in Python can transform the data: compression, encryption...
class PyPacket : public sf::Packet
{
public:
    PyPacket() = default;
    explicit PyPacket(const sf::Packet& other) : sf::Packet(other) {}

protected:
    const void* onSend(std::size_t& size) override
    {
        const py::gil_scoped_acquire gil;
        const py::function function = py::get_override(static_cast<const sf::Packet*>(this), "on_send");
        if (!function)
            return sf::Packet::onSend(size);
        m_sent = function().cast<py::bytes>();
        size = m_sent.size();
        return m_sent.data();
    }
    void onReceive(const void* data, std::size_t size) override
    {
        const py::gil_scoped_acquire gil;
        const py::function function = py::get_override(static_cast<const sf::Packet*>(this), "on_receive");
        if (function)
            function(to_bytes(data, size));
        else
            sf::Packet::onReceive(data, size);
    }

private:
    std::string m_sent;
};

struct SocketPublicist : sf::Socket
{
    using sf::Socket::getNativeHandle;
};

template <typename T>
void bind_number(py::class_<sf::Packet, PyPacket>& packet, const std::string& name)
{
    packet.def(("write_" + name).c_str(), [](sf::Packet& self, T value) -> sf::Packet& { return self << value; }, "value"_a,
               py::return_value_policy::reference);
    packet.def(("read_" + name).c_str(), [](sf::Packet& self) {
        T value{};
        if (!(self >> value))
            throw py::value_error("the packet does not contain enough data");
        return value;
    });
}

void bind_sockets(py::module_& sfml)
{
    /* IpAddress class */
    using Ip = sf::IpAddress;
    py::class_<Ip> ip(sfml, "IpAddress");
    ip.def(py::init<std::uint8_t, std::uint8_t, std::uint8_t, std::uint8_t>(), "byte0"_a, "byte1"_a, "byte2"_a, "byte3"_a)
        .def(py::init<std::uint32_t>(), "address"_a)
        .def_static("resolve", [](const std::string& address) { return Ip::resolve(address); }, "address"_a, nogil(),
                    "The address of a host name or a dotted address, or None")
        .def("to_string", &Ip::toString)
        .def("to_integer", &Ip::toInteger)
        .def_static("get_local_address", &Ip::getLocalAddress, nogil())
        .def_static("get_public_address", &Ip::getPublicAddress, "timeout"_a = sf::Time::Zero, nogil())
        .def_readonly_static("Any", &Ip::Any)
        .def_readonly_static("LocalHost", &Ip::LocalHost)
        .def_readonly_static("Broadcast", &Ip::Broadcast)
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def(py::self < py::self)
        .def(py::self > py::self)
        .def(py::self <= py::self)
        .def(py::self >= py::self)
        .def("__hash__", &Ip::toInteger)
        .def("__str__", &Ip::toString)
        .def("__repr__", [](Ip self) { return "<pysfml11.IpAddress " + self.toString() + ">"; });

    /* Packet class: can be subclassed in Python */
    using Packet = sf::Packet;
    py::class_<Packet, PyPacket> packet(sfml, "Packet",
        "Data to send, written with write_*() and read in the same order with read_*().\n"
        "Subclasses can implement on_send() -> bytes and on_receive(data) to transform it.");
    packet.def(py::init<>())
        .def(py::init<const Packet&>(), "copy"_a)
        .def("append", [](Packet& self, const py::buffer& data) {
            const BytesView view(data);
            self.append(view.data(), view.size());
        }, "data"_a)
        .def_property_readonly("read_position", &Packet::getReadPosition)
        .def("clear", &Packet::clear)
        .def_property_readonly("data", [](const Packet& self) { return to_bytes(self.getData(), self.getDataSize()); })
        .def_property_readonly("data_size", &Packet::getDataSize)
        .def("__len__", &Packet::getDataSize)
        .def("end_of_packet", &Packet::endOfPacket)
        .def("__bool__", [](const Packet& self) { return static_cast<bool>(self); }, "False after reading more than what the packet contains");
    bind_number<bool>(packet, "bool");
    bind_number<std::int8_t>(packet, "int8");
    bind_number<std::uint8_t>(packet, "uint8");
    bind_number<std::int16_t>(packet, "int16");
    bind_number<std::uint16_t>(packet, "uint16");
    bind_number<std::int32_t>(packet, "int32");
    bind_number<std::uint32_t>(packet, "uint32");
    bind_number<std::int64_t>(packet, "int64");
    bind_number<std::uint64_t>(packet, "uint64");
    bind_number<float>(packet, "float");
    bind_number<double>(packet, "double");
    bind_number<sf::String>(packet, "string");
    // std::string in C++: any bytes
    packet.def("write_bytes", [](Packet& self, const py::bytes& data) -> Packet& { return self << static_cast<std::string>(data); }, "data"_a,
               py::return_value_policy::reference)
        .def("read_bytes", [](Packet& self) {
            std::string data;
            if (!(self >> data))
                throw py::value_error("the packet does not contain enough data");
            return py::bytes(data);
        });

    /* Socket class */
    using Socket = sf::Socket;
    using Status = Socket::Status;
    py::class_<Socket> socket(sfml, "Socket");
    py::enum_<Status>(socket, "Status")
        .value("Done", Status::Done)
        .value("NotReady", Status::NotReady)
        .value("Partial", Status::Partial)
        .value("Disconnected", Status::Disconnected)
        .value("Error", Status::Error);
    socket.attr("AnyPort") = int{Socket::AnyPort};
    socket.def_property("blocking", &Socket::isBlocking, &Socket::setBlocking)
        .def_property_readonly("native_handle", &SocketPublicist::getNativeHandle);

    /* TcpSocket class */
    using Tcp = sf::TcpSocket;
    py::class_<Tcp, Socket>(sfml, "TcpSocket")
        .def(py::init<>())
        .def_property_readonly("local_port", &Tcp::getLocalPort)
        .def_property_readonly("remote_address", &Tcp::getRemoteAddress)
        .def_property_readonly("remote_port", &Tcp::getRemotePort)
        .def("connect", &Tcp::connect, "remote_address"_a, "remote_port"_a, "timeout"_a = sf::Time::Zero, nogil())
        .def("disconnect", &Tcp::disconnect)
        .def("send", py::overload_cast<Packet&>(&Tcp::send), "packet"_a, nogil(), "Send a packet, returns the status")
        .def("send", [](Tcp& self, const py::buffer& data) {
            const BytesView view(data);
            std::size_t sent = 0;
            Status status{};
            {
                const py::gil_scoped_release release;
                status = self.send(view.data(), view.size(), sent);
            }
            return std::make_pair(status, sent);
        }, "data"_a, "Send bytes, returns the status and the number of bytes sent")
        .def("receive", py::overload_cast<Packet&>(&Tcp::receive), "packet"_a, nogil(), "Receive a packet, returns the status")
        .def("receive", [](Tcp& self, std::size_t size) {
            std::string data(size, '\0');
            std::size_t received = 0;
            Status status{};
            {
                const py::gil_scoped_release release;
                status = self.receive(data.data(), size, received);
            }
            return py::make_tuple(status, py::bytes(data.data(), received));
        }, "size"_a, "Receive up to size bytes, returns the status and the bytes");

    /* TcpListener class */
    using Listener = sf::TcpListener;
    py::class_<Listener, Socket>(sfml, "TcpListener")
        .def(py::init<>())
        .def_property_readonly("local_port", &Listener::getLocalPort)
        .def("listen", &Listener::listen, "port"_a, "address"_a = Ip::Any)
        .def("close", &Listener::close)
        .def("accept", &Listener::accept, "socket"_a, nogil());

    /* UdpSocket class */
    using Udp = sf::UdpSocket;
    py::class_<Udp, Socket> udp(sfml, "UdpSocket");
    udp.attr("MaxDatagramSize") = std::size_t{Udp::MaxDatagramSize};
    udp.def(py::init<>())
        .def_property_readonly("local_port", &Udp::getLocalPort)
        .def("bind", &Udp::bind, "port"_a, "address"_a = Ip::Any)
        .def("unbind", &Udp::unbind)
        .def("send", py::overload_cast<Packet&, Ip, unsigned short>(&Udp::send), "packet"_a, "remote_address"_a, "remote_port"_a, nogil())
        .def("send", [](Udp& self, const py::buffer& data, Ip address, unsigned short port) {
            const BytesView view(data);
            const py::gil_scoped_release release;
            return self.send(view.data(), view.size(), address, port);
        }, "data"_a, "remote_address"_a, "remote_port"_a)
        .def("receive", [](Udp& self, Packet& packet) {
            std::optional<Ip> address;
            unsigned short port = 0;
            Status status{};
            {
                const py::gil_scoped_release release;
                status = self.receive(packet, address, port);
            }
            return std::make_tuple(status, address, port);
        }, "packet"_a, "Receive a packet, returns the status, and the address and the port of the sender")
        .def("receive", [](Udp& self, std::size_t size) {
            std::string data(size, '\0');
            std::size_t received = 0;
            std::optional<Ip> address;
            unsigned short port = 0;
            Status status{};
            {
                const py::gil_scoped_release release;
                status = self.receive(data.data(), size, received, address, port);
            }
            return py::make_tuple(status, py::bytes(data.data(), received), address, port);
        }, "size"_a, "Receive up to size bytes, returns the status, the bytes, and the address and the port of the sender");

    /* SocketSelector class */
    using Selector = sf::SocketSelector;
    py::class_<Selector>(sfml, "SocketSelector")
        .def(py::init<>())
        .def("add", &Selector::add, "socket"_a, py::keep_alive<1, 2>())
        .def("remove", &Selector::remove, "socket"_a)
        .def("clear", &Selector::clear)
        .def("wait", &Selector::wait, "timeout"_a = sf::Time::Zero, nogil())
        .def("is_ready", &Selector::isReady, "socket"_a);
}

void bind_ftp(py::module_& sfml)
{
    using Ftp = sf::Ftp;
    using Response = Ftp::Response;
    using Status = Response::Status;
    using Mode = Ftp::TransferMode;

    py::class_<Ftp> ftp(sfml, "Ftp");
    py::enum_<Mode>(ftp, "TransferMode").value("Binary", Mode::Binary).value("Ascii", Mode::Ascii).value("Ebcdic", Mode::Ebcdic);

    py::class_<Response> response(ftp, "Response");
    #define S(name) .value(#name, Status::name)
    py::enum_<Status>(response, "Status")
        S(RestartMarkerReply) S(ServiceReadySoon) S(DataConnectionAlreadyOpened) S(OpeningDataConnection) S(Ok) S(PointlessCommand)
        S(SystemStatus) S(DirectoryStatus) S(FileStatus) S(HelpMessage) S(SystemType) S(ServiceReady) S(ClosingConnection)
        S(DataConnectionOpened) S(ClosingDataConnection) S(EnteringPassiveMode) S(LoggedIn) S(FileActionOk) S(DirectoryOk)
        S(NeedPassword) S(NeedAccountToLogIn) S(NeedInformation) S(ServiceUnavailable) S(DataConnectionUnavailable)
        S(TransferAborted) S(FileActionAborted) S(LocalError) S(InsufficientStorageSpace) S(CommandUnknown) S(ParametersUnknown)
        S(CommandNotImplemented) S(BadCommandSequence) S(ParameterNotImplemented) S(NotLoggedIn) S(NeedAccountToStore)
        S(FileUnavailable) S(PageTypeUnknown) S(NotEnoughMemory) S(FilenameNotAllowed) S(InvalidResponse) S(ConnectionFailed)
        S(ConnectionClosed) S(InvalidFile);
    #undef S
    response.def(py::init<Status, std::string>(), "code"_a = Status::InvalidResponse, "message"_a = "")
        .def("is_ok", &Response::isOk)
        .def_property_readonly("status", &Response::getStatus)
        .def_property_readonly("message", [](const Response& self) { return py::bytes(self.getMessage()).attr("decode")("utf-8", "replace"); });
    py::class_<Ftp::DirectoryResponse, Response>(ftp, "DirectoryResponse")
        .def(py::init<const Response&>(), "response"_a)
        .def_property_readonly("directory", &Ftp::DirectoryResponse::getDirectory);
    py::class_<Ftp::ListingResponse, Response>(ftp, "ListingResponse")
        .def(py::init<const Response&, const std::string&>(), "response"_a, "data"_a)
        .def_property_readonly("listing", &Ftp::ListingResponse::getListing);

    ftp.def(py::init<>())
        .def("connect", &Ftp::connect, "server"_a, "port"_a = 21, "timeout"_a = sf::Time::Zero, nogil())
        .def("disconnect", &Ftp::disconnect, nogil())
        .def("login", py::overload_cast<>(&Ftp::login), nogil())
        .def("login", py::overload_cast<const std::string&, const std::string&>(&Ftp::login), "name"_a, "password"_a, nogil())
        .def("keep_alive", &Ftp::keepAlive, nogil())
        .def("get_working_directory", &Ftp::getWorkingDirectory, nogil())
        .def("get_directory_listing", &Ftp::getDirectoryListing, "directory"_a = "", nogil())
        .def("change_directory", &Ftp::changeDirectory, "directory"_a, nogil())
        .def("parent_directory", &Ftp::parentDirectory, nogil())
        .def("create_directory", &Ftp::createDirectory, "name"_a, nogil())
        .def("delete_directory", &Ftp::deleteDirectory, "name"_a, nogil())
        .def("rename_file", &Ftp::renameFile, "file"_a, "new_name"_a, nogil())
        .def("delete_file", &Ftp::deleteFile, "name"_a, nogil())
        .def("download", &Ftp::download, "remote_file"_a, "local_path"_a, "mode"_a = Mode::Binary, nogil())
        .def("upload", &Ftp::upload, "local_file"_a, "remote_path"_a, "mode"_a = Mode::Binary, "append"_a = false, nogil())
        .def("send_command", &Ftp::sendCommand, "command"_a, "parameter"_a = "", nogil());
}

void bind_http(py::module_& sfml)
{
    using Http = sf::Http;
    using Request = Http::Request;
    using Response = Http::Response;
    using Method = Request::Method;
    using Status = Response::Status;

    py::class_<Http> http(sfml, "Http");
    py::class_<Request> request(http, "Request");
    py::enum_<Method>(request, "Method")
        .value("Get", Method::Get)
        .value("Post", Method::Post)
        .value("Head", Method::Head)
        .value("Put", Method::Put)
        .value("Delete", Method::Delete);
    request.def(py::init<const std::string&, Method, const std::string&>(), "uri"_a = "/", "method"_a = Method::Get, "body"_a = "")
        .def("set_field", &Request::setField, "field"_a, "value"_a)
        .def("set_method", &Request::setMethod, "method"_a)
        .def("set_uri", &Request::setUri, "uri"_a)
        .def("set_http_version", &Request::setHttpVersion, "major"_a, "minor"_a)
        .def("set_body", &Request::setBody, "body"_a);

    py::class_<Response> response(http, "Response");
    #define S(name) .value(#name, Status::name)
    py::enum_<Status>(response, "Status")
        S(Ok) S(Created) S(Accepted) S(NoContent) S(ResetContent) S(PartialContent) S(MultipleChoices) S(MovedPermanently)
        S(MovedTemporarily) S(NotModified) S(BadRequest) S(Unauthorized) S(Forbidden) S(NotFound) S(RangeNotSatisfiable)
        S(InternalServerError) S(NotImplemented) S(BadGateway) S(ServiceNotAvailable) S(GatewayTimeout) S(VersionNotSupported)
        S(InvalidResponse) S(ConnectionFailed);
    #undef S
    response.def(py::init<>())
        .def("get_field", &Response::getField, "field"_a)
        .def_property_readonly("status", &Response::getStatus)
        .def_property_readonly("major_http_version", &Response::getMajorHttpVersion)
        .def_property_readonly("minor_http_version", &Response::getMinorHttpVersion)
        .def_property_readonly("body", [](const Response& self) { return py::bytes(self.getBody()); }, "The body, as bytes");

    http.def(py::init<>())
        .def(py::init<const std::string&, unsigned short>(), "host"_a, "port"_a = 0, nogil())
        .def("set_host", &Http::setHost, "host"_a, "port"_a = 0, nogil())
        .def("send_request", &Http::sendRequest, "request"_a, "timeout"_a = sf::Time::Zero, nogil());
}
} // namespace

void bind_network(py::module_& sfml)
{
    bind_sockets(sfml);
    bind_ftp(sfml);
    bind_http(sfml);
}

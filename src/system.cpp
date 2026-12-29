#include "pysfml11.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <type_traits>

#include <pybind11/chrono.h>
#include <pybind11/iostream.h>

namespace
{
// Input streams implemented in Python. SFML can call them from the audio thread.
class PyInputStream : public sf::InputStream, public py::trampoline_self_life_support
{
public:
    std::optional<std::size_t> read(void* data, std::size_t size) override
    {
        return guarded([&]() -> std::optional<std::size_t> {
            const py::function function = overridden("read");
            const py::object result = function(size);
            if (result.is_none())
                return std::nullopt;
            const BytesView view(result.cast<py::buffer>());
            const std::size_t count = std::min(size, view.size());
            std::memcpy(data, view.data(), count);
            return count;
        });
    }
    std::optional<std::size_t> seek(std::size_t position) override
    {
        return guarded([&] { return overridden("seek")(position).cast<std::optional<std::size_t>>(); });
    }
    std::optional<std::size_t> tell() override
    {
        return guarded([&] { return overridden("tell")().cast<std::optional<std::size_t>>(); });
    }
    std::optional<std::size_t> getSize() override
    {
        return guarded([&] { return overridden("get_size")().cast<std::optional<std::size_t>>(); });
    }

private:
    py::function overridden(const char* name) const
    {
        py::function function = py::get_override(static_cast<const sf::InputStream*>(this), name);
        if (!function)
            throw py::type_error(std::string("InputStream.") + name + " is not implemented");
        return function;
    }
    // The callers are C libraries: exceptions must not go through them
    template <typename Function>
    static std::optional<std::size_t> guarded(Function&& function)
    {
        const py::gil_scoped_acquire gil;
        try
        {
            return function();
        }
        catch (py::error_already_set& error)
        {
            error.discard_as_unraisable("pysfml11.InputStream");
        }
        catch (const std::exception& error)
        {
            PyErr_SetString(PyExc_RuntimeError, error.what());
            PyErr_WriteUnraisable(nullptr);
        }
        return std::nullopt;
    }
};

// Owns a copy of the data it reads
struct StreamData
{
    std::string data;
};
class OwningMemoryInputStream : private StreamData, public sf::MemoryInputStream
{
public:
    explicit OwningMemoryInputStream(std::string bytes) :
    StreamData{std::move(bytes)},
    sf::MemoryInputStream(data.data(), data.size())
    {
    }
};

// Sends what SFML logs to sys.stderr, in a with block
class ErrRedirect
{
public:
    void enter() { m_redirect = std::make_unique<py::scoped_ostream_redirect>(sf::err(), py::module_::import("sys").attr("stderr")); }
    void exit() { m_redirect.reset(); }

private:
    std::unique_ptr<py::scoped_ostream_redirect> m_redirect;
};

template <typename Vector, typename T, std::size_t N>
void add_sequence_protocol(py::class_<Vector>& cls)
{
    cls.def(py::init([](const std::array<T, N>& values) {
           if constexpr (N == 2)
               return Vector(values[0], values[1]);
           else
               return Vector(values[0], values[1], values[2]);
       }), "values"_a)
        .def("__len__", [](const Vector&) { return N; })
        .def("__getitem__", [](const Vector& self, std::ptrdiff_t index) {
            if (index < 0)
                index += static_cast<std::ptrdiff_t>(N);
            if (index < 0 || index >= static_cast<std::ptrdiff_t>(N))
                throw py::index_error();
            if constexpr (N == 3)
                if (index == 2)
                    return self.z;
            return index == 0 ? self.x : self.y;
        });
    add_copy(cls);
    py::implicitly_convertible<py::tuple, Vector>();
    py::implicitly_convertible<py::list, Vector>();
}

// The operators shared by the 2D and 3D vectors
template <typename Vector, typename T>
void add_operators(py::class_<Vector>& cls)
{
    cls.def(py::self == py::self).def(py::self != py::self);
    if constexpr (!std::is_same_v<T, bool>)
    {
        cls.def(-py::self)
            .def(py::self += py::self)
            .def(py::self -= py::self)
            .def(py::self + py::self)
            .def(py::self - py::self)
            .def(T() * py::self)
            .def(py::self * T())
            .def(py::self *= T())
            .def("component_wise_mul", &Vector::componentWiseMul, "rhs"_a)
            .def("dot", &Vector::dot, "rhs"_a)
            .def("cross", &Vector::cross, "rhs"_a)
            .def("length_squared", &Vector::lengthSquared);
        if constexpr (std::is_integral_v<T>)
        {
            const auto check = [](T divisor) {
                if (divisor == 0)
                {
                    PyErr_SetString(PyExc_ZeroDivisionError, "division by zero");
                    throw py::error_already_set();
                }
            };
            cls.def("__truediv__", [check](const Vector& self, T divisor) { check(divisor); return self / divisor; }, py::is_operator())
                .def("__floordiv__", [check](const Vector& self, T divisor) { check(divisor); return self / divisor; }, py::is_operator())
                .def("__itruediv__", [check](Vector& self, T divisor) -> Vector& { check(divisor); return self /= divisor; }, py::is_operator())
                .def("component_wise_div", [check](const Vector& self, const Vector& rhs) {
                    check(rhs.x);
                    check(rhs.y);
                    if constexpr (sizeof(Vector) == 3 * sizeof(T))
                        check(rhs.z);
                    return self.componentWiseDiv(rhs);
                }, "rhs"_a);
        }
        else
        {
            cls.def(py::self / T())
                .def(py::self /= T())
                .def("component_wise_div", &Vector::componentWiseDiv, "rhs"_a)
                .def("length", &Vector::length)
                .def("normalized", [](const Vector& self) {
                    if (self == Vector())
                        throw py::value_error("cannot normalize a zero vector");
                    return self.normalized();
                });
        }
    }
}

template <typename T>
void bind_vector2(py::class_<sf::Vector2<T>>& cls, const char* name)
{
    using Vector = sf::Vector2<T>;
    cls.def(py::init<T, T>(), "x"_a = T(), "y"_a = T())
        .def(py::init<const Vector&>(), "vector"_a)
        .def_readwrite("x", &Vector::x)
        .def_readwrite("y", &Vector::y)
        .def("__repr__", [name = std::string(name)](const Vector& self) {
            std::ostringstream stream;
            stream << "<pysfml11." << name << " x=" << self.x << " y=" << self.y << ">";
            return stream.str();
        });
    if constexpr (!std::is_same_v<T, bool>)
        cls.def("perpendicular", &Vector::perpendicular);
    add_operators<Vector, T>(cls);
}

template <typename T>
void bind_vector3(py::class_<sf::Vector3<T>>& cls, const char* name)
{
    using Vector = sf::Vector3<T>;
    cls.def(py::init<T, T, T>(), "x"_a = T(), "y"_a = T(), "z"_a = T())
        .def(py::init<const Vector&>(), "vector"_a)
        .def_readwrite("x", &Vector::x)
        .def_readwrite("y", &Vector::y)
        .def_readwrite("z", &Vector::z)
        .def("__repr__", [name = std::string(name)](const Vector& self) {
            std::ostringstream stream;
            stream << "<pysfml11." << name << " x=" << self.x << " y=" << self.y << " z=" << self.z << ">";
            return stream.str();
        });
    add_operators<Vector, T>(cls);
}

// Explicit conversions only: a tuple of floats must not become a vector of integers through these
template <typename To, typename From>
void add_conversion(py::class_<To>& cls)
{
    cls.def(py::init([](const From& other) { return To(other); }), py::arg("vector").noconvert());
}
} // namespace

void bind_system(py::module_& sfml)
{
    /* Time class */
    py::class_<sf::Time> time(sfml, "Time");
    time.def(py::init<>())
        .def(py::init([](std::chrono::microseconds duration) { return sf::Time(duration); }), "duration"_a)
        .def("as_seconds", &sf::Time::asSeconds)
        .def("as_milliseconds", &sf::Time::asMilliseconds)
        .def("as_microseconds", &sf::Time::asMicroseconds)
        .def("to_duration", &sf::Time::toDuration, "This time as a datetime.timedelta")
        .def_readonly_static("zero", &sf::Time::Zero)
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def(py::self < py::self)
        .def(py::self > py::self)
        .def(py::self <= py::self)
        .def(py::self >= py::self)
        .def(-py::self)
        .def(py::self + py::self)
        .def(py::self += py::self)
        .def(py::self - py::self)
        .def(py::self -= py::self)
        .def(std::int64_t() * py::self)
        .def(py::self * std::int64_t())
        .def(py::self *= std::int64_t())
        .def(py::self / std::int64_t())
        .def(py::self /= std::int64_t())
        .def(float() * py::self)
        .def(py::self * float())
        .def(py::self *= float())
        .def(py::self / float())
        .def(py::self /= float())
        .def(py::self / py::self)
        .def(py::self % py::self)
        .def(py::self %= py::self)
        .def("__repr__", [](sf::Time self) {
            std::ostringstream stream;
            stream << "<pysfml11.Time seconds=" << self.asSeconds() << ">";
            return stream.str();
        });
    add_copy(time);

    sfml.def("seconds", &sf::seconds, "amount"_a);
    sfml.def("milliseconds", &sf::milliseconds, "amount"_a);
    sfml.def("microseconds", &sf::microseconds, "amount"_a);
    sfml.def("sleep", &sf::sleep, "duration"_a, nogil());

    /* Clock class */
    py::class_<sf::Clock>(sfml, "Clock")
        .def(py::init<>())
        .def_property_readonly("elapsed_time", &sf::Clock::getElapsedTime)
        .def("is_running", &sf::Clock::isRunning)
        .def("start", &sf::Clock::start)
        .def("stop", &sf::Clock::stop)
        .def("restart", &sf::Clock::restart)
        .def("reset", &sf::Clock::reset);

    /* Angle class */
    py::class_<sf::Angle> angle(sfml, "Angle");
    angle.def(py::init<>())
        .def("as_degrees", &sf::Angle::asDegrees)
        .def("as_radians", &sf::Angle::asRadians)
        .def("wrap_signed", &sf::Angle::wrapSigned)
        .def("wrap_unsigned", &sf::Angle::wrapUnsigned)
        .def_readonly_static("zero", &sf::Angle::Zero)
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def(py::self < py::self)
        .def(py::self > py::self)
        .def(py::self <= py::self)
        .def(py::self >= py::self)
        .def(-py::self)
        .def(py::self + py::self)
        .def(py::self += py::self)
        .def(py::self - py::self)
        .def(py::self -= py::self)
        .def(float() * py::self)
        .def(py::self * float())
        .def(py::self *= float())
        .def(py::self / float())
        .def(py::self /= float())
        .def(py::self / py::self)
        .def(py::self % py::self)
        .def(py::self %= py::self)
        .def("__repr__", [](sf::Angle self) {
            std::ostringstream stream;
            stream << "<pysfml11.Angle degrees=" << self.asDegrees() << ">";
            return stream.str();
        });
    add_copy(angle);

    sfml.def("degrees", &sf::degrees, "angle"_a);
    sfml.def("radians", &sf::radians, "angle"_a);

    /* Vector classes */
    py::class_<sf::Vector2f> vector2f(sfml, "Vector2f");
    py::class_<sf::Vector2i> vector2i(sfml, "Vector2i");
    py::class_<sf::Vector2u> vector2u(sfml, "Vector2u");
    py::class_<sf::Vector2<bool>> vector2b(sfml, "Vector2b");
    py::class_<sf::Vector3f> vector3f(sfml, "Vector3f");
    py::class_<sf::Vector3i> vector3i(sfml, "Vector3i");
    py::class_<sf::Vector3<unsigned int>> vector3u(sfml, "Vector3u");
    py::class_<sf::Vector3<bool>> vector3b(sfml, "Vector3b");

    bind_vector2(vector2f, "Vector2f");
    bind_vector2(vector2i, "Vector2i");
    bind_vector2(vector2u, "Vector2u");
    bind_vector2(vector2b, "Vector2b");
    bind_vector3(vector3f, "Vector3f");
    bind_vector3(vector3i, "Vector3i");
    bind_vector3(vector3u, "Vector3u");
    bind_vector3(vector3b, "Vector3b");

    add_conversion<sf::Vector2f, sf::Vector2i>(vector2f);
    add_conversion<sf::Vector2f, sf::Vector2u>(vector2f);
    add_conversion<sf::Vector2i, sf::Vector2f>(vector2i);
    add_conversion<sf::Vector2i, sf::Vector2u>(vector2i);
    add_conversion<sf::Vector2u, sf::Vector2f>(vector2u);
    add_conversion<sf::Vector2u, sf::Vector2i>(vector2u);
    add_conversion<sf::Vector3f, sf::Vector3i>(vector3f);
    add_conversion<sf::Vector3i, sf::Vector3f>(vector3i);

    add_sequence_protocol<sf::Vector2f, float, 2>(vector2f);
    add_sequence_protocol<sf::Vector2i, int, 2>(vector2i);
    add_sequence_protocol<sf::Vector2u, unsigned int, 2>(vector2u);
    add_sequence_protocol<sf::Vector2<bool>, bool, 2>(vector2b);
    add_sequence_protocol<sf::Vector3f, float, 3>(vector3f);
    add_sequence_protocol<sf::Vector3i, int, 3>(vector3i);
    add_sequence_protocol<sf::Vector3<unsigned int>, unsigned int, 3>(vector3u);
    add_sequence_protocol<sf::Vector3<bool>, bool, 3>(vector3b);

    // Polar coordinates, and what needs angles
    vector2f.def(py::init<float, sf::Angle>(), "r"_a, "phi"_a)
        .def("angle_to", &sf::Vector2f::angleTo, "rhs"_a)
        .def("angle", &sf::Vector2f::angle)
        .def("rotated_by", &sf::Vector2f::rotatedBy, "phi"_a)
        .def("projected_onto", &sf::Vector2f::projectedOnto, "axis"_a);

    /* InputStream class: can be subclassed in Python */
    py::class_<sf::InputStream, PyInputStream, py::smart_holder>(sfml, "InputStream",
        "Base class of the streams. Subclasses implement read(size) -> bytes, seek(position), tell() and get_size()")
        .def(py::init<>())
        .def("read", [](sf::InputStream& self, std::size_t size) -> std::optional<py::bytes> {
            std::string data(size, '\0');
            const auto count = self.read(data.data(), size);
            if (!count)
                return std::nullopt;
            return py::bytes(data.data(), *count);
        }, "size"_a)
        .def("seek", &sf::InputStream::seek, "position"_a)
        .def("tell", &sf::InputStream::tell)
        .def("get_size", &sf::InputStream::getSize)
        .def_property_readonly("size", &sf::InputStream::getSize);

    /* FileInputStream class */
    py::class_<sf::FileInputStream, sf::InputStream, py::smart_holder>(sfml, "FileInputStream")
        .def(py::init<>())
        .def(py::init<const std::filesystem::path&>(), "filename"_a)
        .def("open", &sf::FileInputStream::open, "filename"_a);

    /* MemoryInputStream class */
    py::class_<OwningMemoryInputStream, sf::InputStream, py::smart_holder>(sfml, "MemoryInputStream")
        .def(py::init([](const py::buffer& data) {
            const BytesView view(data);
            return std::make_unique<OwningMemoryInputStream>(std::string(static_cast<const char*>(view.data()), view.size()));
        }), "data"_a);

    /* sf::err */
    py::class_<ErrRedirect>(sfml, "ErrRedirect", "Context manager which sends what SFML logs to sys.stderr")
        .def(py::init<>())
        .def("__enter__", [](ErrRedirect& self) -> ErrRedirect& { self.enter(); return self; }, py::return_value_policy::reference)
        .def("__exit__", [](ErrRedirect& self, const py::args&) { self.exit(); });
}

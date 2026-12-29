// Helpers shared by all the modules of the binding.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <SFML/Network.hpp>
#include <SFML/System.hpp>
#include <SFML/Window.hpp>

#include <pybind11/operators.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl/filesystem.h>

namespace py = pybind11;
using namespace pybind11::literals;

// sf::String <-> str, through UTF-8
namespace pybind11::detail
{
template <>
struct type_caster<sf::String>
{
    PYBIND11_TYPE_CASTER(sf::String, const_name("str"));

    bool load(handle src, bool)
    {
        if (!src || !PyUnicode_Check(src.ptr()))
            return false;
        Py_ssize_t size = 0;
        const char* data = PyUnicode_AsUTF8AndSize(src.ptr(), &size);
        if (!data)
        {
            PyErr_Clear();
            return false;
        }
        value = sf::String::fromUtf8(data, data + size);
        return true;
    }

    static handle cast(const sf::String& src, return_value_policy, handle)
    {
        const auto utf8 = src.toUtf8();
        return PyUnicode_DecodeUTF8(reinterpret_cast<const char*>(utf8.c_str()),
                                    static_cast<Py_ssize_t>(utf8.size()), "replace");
    }
};
} // namespace pybind11::detail

// For the calls that block, or that can wait for a thread that needs the GIL (the audio thread)
using nogil = py::call_guard<py::gil_scoped_release>;

inline const char* bool_repr(bool value)
{
    return value ? "True" : "False";
}

// SFML objects often point to other objects without owning them (the texture of a sprite, the
// buffer of a sound...). The Python wrapper of the user keeps a reference to the wrapper of the
// used, in its __dict__: unlike py::keep_alive, setting another one releases the previous one.
inline void keep_reference(py::handle user, const char* name, py::handle used)
{
    user.attr("__dict__")[name] = used;
}

// Contiguous memory of a bytes-like object: bytes, bytearray, memoryview, array.array, numpy array...
class BytesView
{
public:
    explicit BytesView(const py::buffer& buffer)
    {
        if (PyObject_GetBuffer(buffer.ptr(), &m_view, PyBUF_C_CONTIGUOUS) != 0)
            throw py::error_already_set();
    }
    ~BytesView() { PyBuffer_Release(&m_view); }
    BytesView(const BytesView&) = delete;
    BytesView& operator=(const BytesView&) = delete;

    const void* data() const { return m_view.buf; }
    std::size_t size() const { return static_cast<std::size_t>(m_view.len); }
    Py_ssize_t itemsize() const { return m_view.itemsize; }

private:
    Py_buffer m_view{};
};

inline py::bytes to_bytes(const void* data, std::size_t size)
{
    return py::bytes(static_cast<const char*>(data), size);
}

// RGBA pixels, from a bytes-like object or a sequence of integers
class Pixels
{
public:
    Pixels(const py::object& pixels, sf::Vector2u size)
    {
        if (PyObject_CheckBuffer(pixels.ptr()))
        {
            const BytesView view(py::reinterpret_borrow<py::buffer>(pixels));
            const auto* data = static_cast<const std::uint8_t*>(view.data());
            m_pixels.assign(data, data + view.size());
        }
        else
        {
            m_pixels = pixels.cast<std::vector<std::uint8_t>>();
        }
        const std::size_t expected = std::size_t{4} * size.x * size.y;
        if (m_pixels.size() != expected)
            throw py::value_error("expected " + std::to_string(expected) + " bytes of RGBA pixels, got " +
                                  std::to_string(m_pixels.size()));
    }
    const std::uint8_t* data() const { return m_pixels.data(); }

private:
    std::vector<std::uint8_t> m_pixels;
};

// 16 bits audio samples, from a buffer of 16 bits integers (or raw bytes) or a sequence of integers
inline std::vector<std::int16_t> to_samples(const py::object& samples)
{
    if (!PyObject_CheckBuffer(samples.ptr()))
        return samples.cast<std::vector<std::int16_t>>();
    const BytesView view(py::reinterpret_borrow<py::buffer>(samples));
    if (view.itemsize() > 2 || view.size() % 2 != 0)
        throw py::value_error("audio samples must be 16 bits integers");
    const auto* data = static_cast<const std::int16_t*>(view.data());
    return {data, data + view.size() / 2};
}

// Copy and pickle-free deepcopy support for the value types
template <typename Class>
void add_copy(Class& cls)
{
    using T = typename Class::type;
    cls.def("__copy__", [](const T& self) { return T(self); });
    cls.def("__deepcopy__", [](const T& self, const py::dict&) { return T(self); }, "memo"_a);
}

void bind_system(py::module_& sfml);
void bind_window(py::module_& sfml);
void bind_graphics(py::module_& sfml);
void bind_audio(py::module_& sfml);
void bind_network(py::module_& sfml);

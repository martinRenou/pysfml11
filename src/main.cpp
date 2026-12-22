#include "pysfml11.hpp"

#define PYSFML_STRINGIFY(a) PYSFML_STRINGIFY_IMPL(a)
#define PYSFML_STRINGIFY_IMPL(a) #a

PYBIND11_MODULE(pysfml11, sfml)
{
    sfml.doc() = R"pbdoc(
        pysfml11
        --------

        Python bindings for SFML 3, the Simple and Fast Multimedia Library.

        .. currentmodule:: pysfml11
    )pbdoc";

    py::register_exception<sf::Exception>(sfml, "Exception", PyExc_RuntimeError);

    bind_system(sfml);
    bind_window(sfml);
    bind_graphics(sfml);
    bind_audio(sfml);
    bind_network(sfml);

    sfml.attr("SFML_VERSION") = py::make_tuple(SFML_VERSION_MAJOR, SFML_VERSION_MINOR, SFML_VERSION_PATCH);

#ifdef VERSION_INFO
    sfml.attr("__version__") = PYSFML_STRINGIFY(VERSION_INFO);
#else
    sfml.attr("__version__") = "dev";
#endif
}

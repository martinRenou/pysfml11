#include "pysfml11.hpp"

#include <cstring>
#include <memory>
#include <type_traits>

namespace
{
constexpr auto copy = py::return_value_policy::copy;
constexpr auto reference = py::return_value_policy::reference;
constexpr auto reference_internal = py::return_value_policy::reference_internal;

// Vertices, from a sequence of Vertex or from a bytes-like object with the layout of sf::Vertex:
// 2 floats (position), 4 bytes (color), 2 floats (texture coordinates)
static_assert(sizeof(sf::Vertex) == 20 && std::is_trivially_copyable_v<sf::Vertex>);
std::vector<sf::Vertex> to_vertices(const py::object& vertices)
{
    if (!PyObject_CheckBuffer(vertices.ptr()))
        return vertices.cast<std::vector<sf::Vertex>>();
    const BytesView view(py::reinterpret_borrow<py::buffer>(vertices));
    if (view.size() % sizeof(sf::Vertex) != 0)
        throw py::value_error("a buffer of vertices must have 20 bytes per vertex");
    std::vector<sf::Vertex> result(view.size() / sizeof(sf::Vertex));
    if (!result.empty())
        std::memcpy(static_cast<void*>(result.data()), view.data(), view.size());
    return result;
}

// Drawables implemented in Python: they define draw(target, states)
class PyDrawable : public sf::Drawable
{
protected:
    void draw(sf::RenderTarget& target, sf::RenderStates states) const override
    {
        PYBIND11_OVERRIDE_PURE(void, sf::Drawable, draw, &target, states);
    }
};

// Shapes implemented in Python: they define get_point_count() and get_point(index), and call update()
class PyShape : public sf::Shape
{
public:
    using sf::Shape::update;
    std::size_t getPointCount() const override { PYBIND11_OVERRIDE_PURE_NAME(std::size_t, sf::Shape, "get_point_count", getPointCount); }
    sf::Vector2f getPoint(std::size_t index) const override { PYBIND11_OVERRIDE_PURE_NAME(sf::Vector2f, sf::Shape, "get_point", getPoint, index); }
    sf::Vector2f getGeometricCenter() const override { PYBIND11_OVERRIDE_NAME(sf::Vector2f, sf::Shape, "get_geometric_center", getGeometricCenter); }
};
struct ShapePublicist : sf::Shape
{
    using sf::Shape::update;
};

// The size of a loaded texture or image, for an index or a rectangle to stay inside
void check_inside(sf::Vector2u size, sf::Vector2u dest, sf::Vector2u container)
{
    if (dest.x > container.x || size.x > container.x - dest.x || dest.y > container.y || size.y > container.y - dest.y)
        throw py::value_error("the updated area must be inside the texture");
}

template <typename T>
void bind_rect(py::module_& sfml, const char* name)
{
    using Rect = sf::Rect<T>;
    py::class_<Rect> cls(sfml, name);
    cls.def(py::init<sf::Vector2<T>, sf::Vector2<T>>(), "position"_a = sf::Vector2<T>(), "size"_a = sf::Vector2<T>())
        .def_readwrite("position", &Rect::position)
        .def_readwrite("size", &Rect::size)
        .def_property_readonly("center", &Rect::getCenter)
        .def("contains", &Rect::contains, "point"_a)
        .def("find_intersection", &Rect::findIntersection, "rectangle"_a, "The common area of two rectangles, or None")
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def("__repr__", [name = std::string(name)](const Rect& self) {
            std::ostringstream stream;
            stream << "<pysfml11." << name << " position=(" << self.position.x << ", " << self.position.y << ") size=("
                   << self.size.x << ", " << self.size.y << ")>";
            return stream.str();
        });
    add_copy(cls);
}

template <typename Vec, typename T>
void bind_vec4(py::module_& glsl, const char* name)
{
    py::class_<Vec> cls(glsl, name);
    cls.def(py::init<T, T, T, T>(), "x"_a = T(), "y"_a = T(), "z"_a = T(), "w"_a = T())
        .def(py::init<const Vec&>(), "vector"_a);
    if constexpr (!std::is_same_v<T, bool>)
        cls.def(py::init<sf::Color>(), "color"_a);
    cls.def(py::init([](const std::array<T, 4>& v) { return Vec(v[0], v[1], v[2], v[3]); }), "values"_a)
        .def_readwrite("x", &Vec::x)
        .def_readwrite("y", &Vec::y)
        .def_readwrite("z", &Vec::z)
        .def_readwrite("w", &Vec::w)
        .def("__repr__", [name = std::string(name)](const Vec& self) {
            const auto text = [](T value) {
                std::ostringstream stream;
                if constexpr (std::is_same_v<T, bool>)
                    stream << bool_repr(value);
                else
                    stream << value;
                return stream.str();
            };
            return "<pysfml11.Glsl." + name + " x=" + text(self.x) + " y=" + text(self.y) + " z=" + text(self.z) + " w=" + text(self.w) + ">";
        });
    add_copy(cls);
    py::implicitly_convertible<py::tuple, Vec>();
}

void bind_values(py::module_& sfml)
{
    bind_rect<int>(sfml, "IntRect");
    bind_rect<float>(sfml, "FloatRect");

    /* Color class */
    py::class_<sf::Color> color(sfml, "Color");
    color.def(py::init<>())
        .def(py::init<std::uint8_t, std::uint8_t, std::uint8_t, std::uint8_t>(), "r"_a, "g"_a, "b"_a, "a"_a = 255)
        .def(py::init<std::uint32_t>(), "color"_a)
        .def(py::init([](const py::tuple& values) {
            if (values.size() != 3 && values.size() != 4)
                throw py::value_error("a color has 3 or 4 components");
            const auto component = [&](std::size_t i) { return values[i].cast<std::uint8_t>(); };
            return sf::Color(component(0), component(1), component(2), values.size() == 4 ? component(3) : std::uint8_t{255});
        }), "values"_a)
        .def("to_integer", &sf::Color::toInteger)
        .def_readwrite("r", &sf::Color::r)
        .def_readwrite("g", &sf::Color::g)
        .def_readwrite("b", &sf::Color::b)
        .def_readwrite("a", &sf::Color::a)
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def(py::self + py::self)
        .def(py::self - py::self)
        .def(py::self * py::self)
        .def(py::self += py::self)
        .def(py::self -= py::self)
        .def(py::self *= py::self)
        .def("__repr__", [](sf::Color self) {
            std::ostringstream stream;
            stream << "<pysfml11.Color r=" << int(self.r) << " g=" << int(self.g) << " b=" << int(self.b) << " a=" << int(self.a) << ">";
            return stream.str();
        });
    // By value: changing Color.Red must not change it for everybody
    for (const auto& [name, value] : std::initializer_list<std::pair<const char*, sf::Color>>{
             {"Black", sf::Color::Black}, {"White", sf::Color::White}, {"Red", sf::Color::Red}, {"Green", sf::Color::Green},
             {"Blue", sf::Color::Blue}, {"Yellow", sf::Color::Yellow}, {"Magenta", sf::Color::Magenta}, {"Cyan", sf::Color::Cyan},
             {"Transparent", sf::Color::Transparent}})
        color.def_property_readonly_static(name, [value = value](const py::object&) { return value; });
    add_copy(color);
    py::implicitly_convertible<py::tuple, sf::Color>();

    /* Transform class */
    py::class_<sf::Transform> transform(sfml, "Transform");
    using Transform = sf::Transform;
    transform.def(py::init<>())
        .def(py::init<float, float, float, float, float, float, float, float, float>())
        .def_property_readonly("matrix", [](const Transform& self) { return std::vector<float>(self.getMatrix(), self.getMatrix() + 16); })
        .def_property_readonly("inverse", &Transform::getInverse)
        .def("transform_point", &Transform::transformPoint, "point"_a)
        .def("transform_rect", &Transform::transformRect, "rectangle"_a)
        // These return the transform itself, so that calls can be chained
        .def("combine", &Transform::combine, "transform"_a, reference)
        .def("translate", &Transform::translate, "offset"_a, reference)
        .def("rotate", py::overload_cast<sf::Angle>(&Transform::rotate), "angle"_a, reference)
        .def("rotate", py::overload_cast<sf::Angle, sf::Vector2f>(&Transform::rotate), "angle"_a, "center"_a, reference)
        .def("scale", py::overload_cast<sf::Vector2f>(&Transform::scale), "factors"_a, reference)
        .def("scale", py::overload_cast<sf::Vector2f, sf::Vector2f>(&Transform::scale), "factors"_a, "center"_a, reference)
        .def_property_readonly_static("identity", [](const py::object&) { return Transform(); })
        .def(py::self * py::self)
        .def(py::self *= py::self)
        .def(py::self * sf::Vector2f())
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def("__repr__", [](const Transform& self) {
            const float* m = self.getMatrix();
            std::ostringstream stream;
            stream << "<pysfml11.Transform [" << m[0] << ", " << m[4] << ", " << m[12] << "], [" << m[1] << ", " << m[5] << ", "
                   << m[13] << "], [" << m[3] << ", " << m[7] << ", " << m[15] << "]>";
            return stream.str();
        });
    add_copy(transform);

    /* Glsl types */
    py::module_ glsl = sfml.def_submodule("Glsl");
    for (const char* n : {"2", "3"})
        for (const auto& [prefix, suffix] : std::initializer_list<std::pair<const char*, const char*>>{{"Vec", "f"}, {"Ivec", "i"}, {"Bvec", "b"}})
            glsl.attr((std::string(prefix) + n).c_str()) = sfml.attr((std::string("Vector") + n + suffix).c_str());
    bind_vec4<sf::Glsl::Vec4, float>(glsl, "Vec4");
    bind_vec4<sf::Glsl::Ivec4, int>(glsl, "Ivec4");
    bind_vec4<sf::Glsl::Bvec4, bool>(glsl, "Bvec4");
    py::class_<sf::Glsl::Mat3>(glsl, "Mat3")
        .def(py::init([](const std::array<float, 9>& array) { return sf::Glsl::Mat3(array.data()); }), "array"_a)
        .def(py::init<const sf::Transform&>(), "transform"_a);
    py::class_<sf::Glsl::Mat4>(glsl, "Mat4")
        .def(py::init([](const std::array<float, 16>& array) { return sf::Glsl::Mat4(array.data()); }), "array"_a)
        .def(py::init<const sf::Transform&>(), "transform"_a);

    /* BlendMode class */
    py::class_<sf::BlendMode> blend_mode(sfml, "BlendMode");
    using Factor = sf::BlendMode::Factor;
    using Equation = sf::BlendMode::Equation;
    py::enum_<Factor>(blend_mode, "Factor")
        .value("Zero", Factor::Zero)
        .value("One", Factor::One)
        .value("SrcColor", Factor::SrcColor)
        .value("OneMinusSrcColor", Factor::OneMinusSrcColor)
        .value("DstColor", Factor::DstColor)
        .value("OneMinusDstColor", Factor::OneMinusDstColor)
        .value("SrcAlpha", Factor::SrcAlpha)
        .value("OneMinusSrcAlpha", Factor::OneMinusSrcAlpha)
        .value("DstAlpha", Factor::DstAlpha)
        .value("OneMinusDstAlpha", Factor::OneMinusDstAlpha);
    py::enum_<Equation>(blend_mode, "Equation")
        .value("Add", Equation::Add)
        .value("Subtract", Equation::Subtract)
        .value("ReverseSubtract", Equation::ReverseSubtract)
        .value("Min", Equation::Min)
        .value("Max", Equation::Max);
    blend_mode.def(py::init<>())
        .def(py::init<Factor, Factor, Equation>(), "source_factor"_a, "destination_factor"_a, "blend_equation"_a = Equation::Add)
        .def(py::init<Factor, Factor, Equation, Factor, Factor, Equation>(), "color_source_factor"_a, "color_destination_factor"_a,
             "color_blend_equation"_a, "alpha_source_factor"_a, "alpha_destination_factor"_a, "alpha_blend_equation"_a)
        .def_readwrite("color_src_factor", &sf::BlendMode::colorSrcFactor)
        .def_readwrite("color_dst_factor", &sf::BlendMode::colorDstFactor)
        .def_readwrite("color_equation", &sf::BlendMode::colorEquation)
        .def_readwrite("alpha_src_factor", &sf::BlendMode::alphaSrcFactor)
        .def_readwrite("alpha_dst_factor", &sf::BlendMode::alphaDstFactor)
        .def_readwrite("alpha_equation", &sf::BlendMode::alphaEquation)
        .def(py::self == py::self)
        .def(py::self != py::self);
    add_copy(blend_mode);
    sfml.attr("BlendAlpha") = sf::BlendAlpha;
    sfml.attr("BlendAdd") = sf::BlendAdd;
    sfml.attr("BlendMultiply") = sf::BlendMultiply;
    sfml.attr("BlendMin") = sf::BlendMin;
    sfml.attr("BlendMax") = sf::BlendMax;
    sfml.attr("BlendNone") = sf::BlendNone;

    /* StencilMode class. Stencil values are integers */
    using Comparison = sf::StencilComparison;
    using Operation = sf::StencilUpdateOperation;
    py::enum_<Comparison>(sfml, "StencilComparison")
        .value("Never", Comparison::Never)
        .value("Less", Comparison::Less)
        .value("LessEqual", Comparison::LessEqual)
        .value("Greater", Comparison::Greater)
        .value("GreaterEqual", Comparison::GreaterEqual)
        .value("Equal", Comparison::Equal)
        .value("NotEqual", Comparison::NotEqual)
        .value("Always", Comparison::Always);
    py::enum_<Operation>(sfml, "StencilUpdateOperation")
        .value("Keep", Operation::Keep)
        .value("Zero", Operation::Zero)
        .value("Replace", Operation::Replace)
        .value("Increment", Operation::Increment)
        .value("Decrement", Operation::Decrement)
        .value("Invert", Operation::Invert);
    py::class_<sf::StencilMode> stencil_mode(sfml, "StencilMode");
    stencil_mode
        .def(py::init([](Comparison comparison, Operation operation, unsigned int reference_value, unsigned int mask, bool only) {
            return sf::StencilMode{comparison, operation, reference_value, mask, only};
        }), "stencil_comparison"_a = Comparison::Always, "stencil_update_operation"_a = Operation::Keep,
            "stencil_reference"_a = 0u, "stencil_mask"_a = ~0u, "stencil_only"_a = false)
        .def_readwrite("stencil_comparison", &sf::StencilMode::stencilComparison)
        .def_readwrite("stencil_update_operation", &sf::StencilMode::stencilUpdateOperation)
        .def_property("stencil_reference", [](const sf::StencilMode& self) { return self.stencilReference.value; },
                      [](sf::StencilMode& self, unsigned int value) { self.stencilReference = value; })
        .def_property("stencil_mask", [](const sf::StencilMode& self) { return self.stencilMask.value; },
                      [](sf::StencilMode& self, unsigned int value) { self.stencilMask = value; })
        .def_readwrite("stencil_only", &sf::StencilMode::stencilOnly)
        .def(py::self == py::self)
        .def(py::self != py::self);
    add_copy(stencil_mode);

    /* Primitive types */
    py::enum_<sf::PrimitiveType>(sfml, "PrimitiveType")
        .value("Points", sf::PrimitiveType::Points)
        .value("Lines", sf::PrimitiveType::Lines)
        .value("LineStrip", sf::PrimitiveType::LineStrip)
        .value("Triangles", sf::PrimitiveType::Triangles)
        .value("TriangleStrip", sf::PrimitiveType::TriangleStrip)
        .value("TriangleFan", sf::PrimitiveType::TriangleFan)
        .export_values();

    py::enum_<sf::CoordinateType>(sfml, "CoordinateType")
        .value("Normalized", sf::CoordinateType::Normalized)
        .value("Pixels", sf::CoordinateType::Pixels);

    /* Vertex class */
    py::class_<sf::Vertex> vertex(sfml, "Vertex");
    vertex
        .def(py::init([](sf::Vector2f position, sf::Color color, sf::Vector2f tex_coords) { return sf::Vertex{position, color, tex_coords}; }),
             "position"_a = sf::Vector2f(), "color"_a = sf::Color::White, "tex_coords"_a = sf::Vector2f())
        .def_readwrite("position", &sf::Vertex::position)
        .def_readwrite("color", &sf::Vertex::color)
        .def_readwrite("tex_coords", &sf::Vertex::texCoords)
        .def("__repr__", [](const sf::Vertex& self) {
            std::ostringstream stream;
            stream << "<pysfml11.Vertex position=(" << self.position.x << ", " << self.position.y << ") color=(" << int(self.color.r)
                   << ", " << int(self.color.g) << ", " << int(self.color.b) << ", " << int(self.color.a) << ") tex_coords=("
                   << self.texCoords.x << ", " << self.texCoords.y << ")>";
            return stream.str();
        });
    add_copy(vertex);

    /* View class */
    py::class_<sf::View> view(sfml, "View");
    view.def(py::init<>())
        .def(py::init<const sf::FloatRect&>(), "rectangle"_a)
        .def(py::init<sf::Vector2f, sf::Vector2f>(), "center"_a, "size"_a)
        .def_property("center", &sf::View::getCenter, &sf::View::setCenter)
        .def_property("size", &sf::View::getSize, &sf::View::setSize)
        .def_property("rotation", &sf::View::getRotation, &sf::View::setRotation)
        .def_property("viewport", [](const sf::View& self) { return sf::FloatRect(self.getViewport()); }, &sf::View::setViewport)
        .def_property("scissor", [](const sf::View& self) { return sf::FloatRect(self.getScissor()); }, &sf::View::setScissor)
        .def("move", &sf::View::move, "offset"_a)
        .def("rotate", &sf::View::rotate, "angle"_a)
        .def("zoom", &sf::View::zoom, "factor"_a)
        .def_property_readonly("transform", &sf::View::getTransform, copy)
        .def_property_readonly("inverse_transform", &sf::View::getInverseTransform, copy);
    add_copy(view);
}

void bind_resources(py::module_& sfml)
{
    /* Image class */
    py::class_<sf::Image> image(sfml, "Image");
    image.def(py::init<>())
        .def(py::init([](const py::bytes& data) {
            const std::string_view view = data;
            return sf::Image(view.data(), view.size());
        }), "data"_a)
        .def(py::init<const std::filesystem::path&>(), "filename"_a)
        .def(py::init<sf::InputStream&>(), "stream"_a)
        .def(py::init([](sf::Vector2u size, sf::Color color) { return sf::Image(size, color); }), "size"_a, "color"_a = sf::Color::Black)
        .def(py::init([](sf::Vector2u size, const py::buffer& pixels) { return sf::Image(size, Pixels(pixels, size).data()); }), "size"_a, "pixels"_a)
        .def(py::init([](sf::Vector2u size, const py::list& pixels) { return sf::Image(size, Pixels(pixels, size).data()); }), "size"_a, "pixels"_a)
        .def("resize", [](sf::Image& self, sf::Vector2u size, sf::Color color) { self.resize(size, color); }, "size"_a, "color"_a = sf::Color::Black)
        .def("resize", [](sf::Image& self, sf::Vector2u size, const py::buffer& pixels) { self.resize(size, Pixels(pixels, size).data()); },
             "size"_a, "pixels"_a)
        .def("resize", [](sf::Image& self, sf::Vector2u size, const py::list& pixels) { self.resize(size, Pixels(pixels, size).data()); },
             "size"_a, "pixels"_a)
        .def("load_from_file", &sf::Image::loadFromFile, "filename"_a)
        .def("load_from_memory", [](sf::Image& self, const py::buffer& data) {
            const BytesView view(data);
            return self.loadFromMemory(view.data(), view.size());
        }, "data"_a)
        .def("load_from_stream", &sf::Image::loadFromStream, "stream"_a)
        .def("save_to_file", &sf::Image::saveToFile, "filename"_a)
        .def("save_to_memory", [](const sf::Image& self, const std::string& format) -> std::optional<py::bytes> {
            const auto data = self.saveToMemory(format);
            if (!data)
                return std::nullopt;
            return to_bytes(data->data(), data->size());
        }, "format"_a, "The encoded image (format: 'png', 'jpg', 'bmp' or 'tga'), or None")
        .def_property_readonly("size", &sf::Image::getSize)
        .def_property_readonly("pixels", [](const sf::Image& self) {
            const auto size = self.getSize();
            return to_bytes(self.getPixelsPtr(), std::size_t{4} * size.x * size.y);
        }, "A copy of the RGBA pixels, as bytes")
        .def("create_mask_from_color", &sf::Image::createMaskFromColor, "color"_a, "alpha"_a = 0)
        .def("copy", &sf::Image::copy, "source"_a, "dest"_a, "source_rect"_a = sf::IntRect(), "apply_alpha"_a = false)
        .def("set_pixel", [](sf::Image& self, sf::Vector2u coords, sf::Color color) {
            if (coords.x >= self.getSize().x || coords.y >= self.getSize().y)
                throw py::index_error("pixel out of the image");
            self.setPixel(coords, color);
        }, "coords"_a, "color"_a)
        .def("get_pixel", [](const sf::Image& self, sf::Vector2u coords) {
            if (coords.x >= self.getSize().x || coords.y >= self.getSize().y)
                throw py::index_error("pixel out of the image");
            return self.getPixel(coords);
        }, "coords"_a)
        .def("flip_horizontally", &sf::Image::flipHorizontally)
        .def("flip_vertically", &sf::Image::flipVertically);
    add_copy(image);

    /* Texture class */
    using Texture = sf::Texture;
    py::class_<Texture> texture(sfml, "Texture");
    texture.def(py::init<>())
        .def(py::init([](const py::bytes& data, bool srgb, const sf::IntRect& area) {
            const std::string_view view = data;
            return Texture(view.data(), view.size(), srgb, area);
        }), "data"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def(py::init<const std::filesystem::path&, bool, const sf::IntRect&>(), "filename"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def(py::init<sf::InputStream&, bool, const sf::IntRect&>(), "stream"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def(py::init<const sf::Image&, bool, const sf::IntRect&>(), "image"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def(py::init<sf::Vector2u, bool>(), "size"_a, "s_rgb"_a = false)
        .def("resize", &Texture::resize, "size"_a, "s_rgb"_a = false)
        .def("load_from_file", &Texture::loadFromFile, "filename"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def("load_from_memory", [](Texture& self, const py::buffer& data, bool srgb, const sf::IntRect& area) {
            const BytesView view(data);
            return self.loadFromMemory(view.data(), view.size(), srgb, area);
        }, "data"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def("load_from_stream", &Texture::loadFromStream, "stream"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def("load_from_image", &Texture::loadFromImage, "image"_a, "s_rgb"_a = false, "area"_a = sf::IntRect())
        .def_property_readonly("size", &Texture::getSize)
        .def("copy_to_image", &Texture::copyToImage)
        .def("update", [](Texture& self, const Texture& other, sf::Vector2u dest) {
            check_inside(other.getSize(), dest, self.getSize());
            self.update(other, dest);
        }, "texture"_a, "dest"_a = sf::Vector2u())
        .def("update", [](Texture& self, const sf::Image& other, sf::Vector2u dest) {
            check_inside(other.getSize(), dest, self.getSize());
            self.update(other, dest);
        }, "image"_a, "dest"_a = sf::Vector2u())
        .def("update", [](Texture& self, const sf::Window& window, sf::Vector2u dest) {
            check_inside(window.getSize(), dest, self.getSize());
            self.update(window, dest);
        }, "window"_a, "dest"_a = sf::Vector2u())
        .def("update", [](Texture& self, const py::object& pixels, const std::optional<sf::Vector2u>& size, sf::Vector2u dest) {
            const auto area = size.value_or(self.getSize());
            check_inside(area, dest, self.getSize());
            self.update(Pixels(pixels, area).data(), area, dest);
        }, "pixels"_a, "size"_a = py::none(), "dest"_a = sf::Vector2u())
        .def_property("smooth", &Texture::isSmooth, &Texture::setSmooth)
        .def_property_readonly("srgb", &Texture::isSrgb)
        .def_property("repeated", &Texture::isRepeated, &Texture::setRepeated)
        .def("generate_mipmap", &Texture::generateMipmap)
        .def("swap", &Texture::swap, "right"_a)
        .def_property_readonly("native_handle", &Texture::getNativeHandle)
        .def_static("bind", &Texture::bind, "texture"_a, "coordinate_type"_a = sf::CoordinateType::Normalized)
        .def_static("get_maximum_size", &Texture::getMaximumSize);
    texture.attr("CoordinateType") = sfml.attr("CoordinateType");
    add_copy(texture);

    /* Glyph class */
    py::class_<sf::Glyph>(sfml, "Glyph")
        .def(py::init<>())
        .def_readonly("advance", &sf::Glyph::advance)
        .def_readonly("lsb_delta", &sf::Glyph::lsbDelta)
        .def_readonly("rsb_delta", &sf::Glyph::rsbDelta)
        .def_readonly("bounds", &sf::Glyph::bounds)
        .def_readonly("texture_rect", &sf::Glyph::textureRect);

    /* Font class. FreeType reads the file, the memory or the stream as long as the font is used. */
    py::class_<sf::Font> font(sfml, "Font", py::dynamic_attr());
    py::class_<sf::Font::Info>(font, "Info").def_readonly("family", &sf::Font::Info::family);
    font.def(py::init<>())
        .def(py::init([](const py::bytes& data) {
            const std::string_view view = data;
            return sf::Font(view.data(), view.size());
        }), "data"_a, py::keep_alive<1, 2>())
        .def(py::init<const std::filesystem::path&>(), "filename"_a)
        .def(py::init<sf::InputStream&>(), "stream"_a, py::keep_alive<1, 2>())
        .def(py::init<const sf::Font&>(), "copy"_a, py::keep_alive<1, 2>())
        .def("open_from_file", &sf::Font::openFromFile, "filename"_a)
        .def("open_from_memory", [](const py::object& self, const py::bytes& data) {
            const std::string_view view = data;
            const bool opened = self.cast<sf::Font&>().openFromMemory(view.data(), view.size());
            keep_reference(self, "_source", data);
            return opened;
        }, "data"_a)
        .def("open_from_stream", [](const py::object& self, const py::object& stream) {
            const bool opened = self.cast<sf::Font&>().openFromStream(stream.cast<sf::InputStream&>());
            keep_reference(self, "_source", stream);
            return opened;
        }, "stream"_a)
        .def_property_readonly("info", &sf::Font::getInfo, copy)
        .def("get_glyph", [](const sf::Font& self, char32_t code_point, unsigned int size, bool bold, float outline) {
            return sf::Glyph(self.getGlyph(code_point, size, bold, outline));
        }, "code_point"_a, "character_size"_a, "bold"_a = false, "outline_thickness"_a = 0)
        .def("has_glyph", &sf::Font::hasGlyph, "code_point"_a)
        .def("get_kerning", [](const sf::Font& self, char32_t first, char32_t second, unsigned int size, bool bold) {
            return self.getKerning(first, second, size, bold);
        }, "first"_a, "second"_a, "character_size"_a, "bold"_a = false)
        .def("get_line_spacing", &sf::Font::getLineSpacing, "character_size"_a)
        .def("get_underline_position", &sf::Font::getUnderlinePosition, "character_size"_a)
        .def("get_underline_thickness", &sf::Font::getUnderlineThickness, "character_size"_a)
        .def("get_texture", &sf::Font::getTexture, "character_size"_a, reference_internal)
        .def_property("smooth", &sf::Font::isSmooth, &sf::Font::setSmooth);

    /* Shader class */
    using Shader = sf::Shader;
    using Path = std::filesystem::path;
    using Source = std::string_view;
    using Stream = sf::InputStream;
    py::class_<Shader> shader(sfml, "Shader", py::dynamic_attr());
    py::enum_<Shader::Type>(shader, "Type")
        .value("Vertex", Shader::Type::Vertex)
        .value("Geometry", Shader::Type::Geometry)
        .value("Fragment", Shader::Type::Fragment)
        .export_values();
    py::class_<Shader::CurrentTextureType>(shader, "CurrentTextureType");
    shader.attr("CurrentTexture") = Shader::CurrentTextureType{};

    shader.def(py::init<>())
        // The constructors of SFML: in Python a file name and a source code have the same type
        .def_static("from_file", [](const Path& f, Shader::Type type) { return Shader(f, type); }, "filename"_a, "type"_a)
        .def_static("from_file", [](const Path& v, const Path& f) { return Shader(v, f); }, "vertex_filename"_a, "fragment_filename"_a)
        .def_static("from_file", [](const Path& v, const Path& g, const Path& f) { return Shader(v, g, f); },
                    "vertex_filename"_a, "geometry_filename"_a, "fragment_filename"_a)
        .def_static("from_memory", [](Source s, Shader::Type type) { return Shader(s, type); }, "shader"_a, "type"_a)
        .def_static("from_memory", [](Source v, Source f) { return Shader(v, f); }, "vertex_shader"_a, "fragment_shader"_a)
        .def_static("from_memory", [](Source v, Source g, Source f) { return Shader(v, g, f); }, "vertex_shader"_a, "geometry_shader"_a, "fragment_shader"_a)
        .def_static("from_stream", [](Stream& s, Shader::Type type) { return Shader(s, type); }, "shader"_a, "type"_a)
        .def_static("from_stream", [](Stream& v, Stream& f) { return Shader(v, f); }, "vertex_shader"_a, "fragment_shader"_a)
        .def_static("from_stream", [](Stream& v, Stream& g, Stream& f) { return Shader(v, g, f); }, "vertex_shader"_a, "geometry_shader"_a, "fragment_shader"_a)

        .def("load_from_file", py::overload_cast<const Path&, Shader::Type>(&Shader::loadFromFile), "filename"_a, "type"_a)
        .def("load_from_file", py::overload_cast<const Path&, const Path&>(&Shader::loadFromFile), "vertex_filename"_a, "fragment_filename"_a)
        .def("load_from_file", py::overload_cast<const Path&, const Path&, const Path&>(&Shader::loadFromFile),
             "vertex_filename"_a, "geometry_filename"_a, "fragment_filename"_a)
        .def("load_from_memory", py::overload_cast<Source, Shader::Type>(&Shader::loadFromMemory), "shader"_a, "type"_a)
        .def("load_from_memory", py::overload_cast<Source, Source>(&Shader::loadFromMemory), "vertex_shader"_a, "fragment_shader"_a)
        .def("load_from_memory", py::overload_cast<Source, Source, Source>(&Shader::loadFromMemory),
             "vertex_shader"_a, "geometry_shader"_a, "fragment_shader"_a)
        .def("load_from_stream", py::overload_cast<Stream&, Shader::Type>(&Shader::loadFromStream), "shader"_a, "type"_a)
        .def("load_from_stream", py::overload_cast<Stream&, Stream&>(&Shader::loadFromStream), "vertex_shader"_a, "fragment_shader"_a)
        .def("load_from_stream", py::overload_cast<Stream&, Stream&, Stream&>(&Shader::loadFromStream),
             "vertex_shader"_a, "geometry_shader"_a, "fragment_shader"_a);

    // The first matching overload is used. True and False are integers too, and integers are valid floats.
    shader.def("set_uniform", [](Shader& self, const std::string& name, bool x) { self.setUniform(name, x); }, "name"_a, py::arg("x").noconvert())
        .def("set_uniform", [](Shader& self, const std::string& name, int x) { self.setUniform(name, x); }, "name"_a, "x"_a)
        .def("set_uniform", [](Shader& self, const std::string& name, float x) { self.setUniform(name, x); }, "name"_a, "x"_a);
    const auto uniform = [&shader](auto tag, const char* argument) {
        using T = decltype(tag);
        shader.def("set_uniform", [](Shader& self, const std::string& name, const T& value) { self.setUniform(name, value); }, "name"_a, py::arg(argument));
    };
    uniform(sf::Glsl::Vec2(), "vector");
    uniform(sf::Glsl::Vec3(), "vector");
    uniform(sf::Glsl::Vec4(), "vector");
    uniform(sf::Glsl::Ivec2(), "vector");
    uniform(sf::Glsl::Ivec3(), "vector");
    uniform(sf::Glsl::Ivec4(), "vector");
    uniform(sf::Glsl::Bvec2(), "vector");
    uniform(sf::Glsl::Bvec3(), "vector");
    uniform(sf::Glsl::Bvec4(), "vector");
    uniform(sf::Glsl::Mat3(sf::Transform()), "matrix");
    uniform(sf::Glsl::Mat4(sf::Transform()), "matrix");
    uniform(Shader::CurrentTextureType{}, "current_texture");
    shader.def("set_uniform", [](const py::object& self, const std::string& name, const Texture& texture) {
        self.cast<Shader&>().setUniform(name, texture);
        keep_reference(self, ("_texture_" + name).c_str(), py::cast(&texture));
    }, "name"_a, "texture"_a);

    const auto uniform_array = [&shader](auto tag, const char* argument) {
        using T = decltype(tag);
        shader.def("set_uniform_array", [](Shader& self, const std::string& name, const std::vector<T>& values) {
            self.setUniformArray(name, values.data(), values.size());
        }, "name"_a, py::arg(argument));
    };
    uniform_array(float(), "scalars");
    uniform_array(sf::Glsl::Vec2(), "vectors");
    uniform_array(sf::Glsl::Vec3(), "vectors");
    uniform_array(sf::Glsl::Vec4(), "vectors");
    // The matrices have no default constructor, so no std::vector caster
    const auto matrix_array = [&shader](auto tag) {
        using T = decltype(tag);
        shader.def("set_uniform_array", [](Shader& self, const std::string& name, const std::vector<const T*>& values) {
            std::vector<T> matrices;
            for (const T* value : values)
            {
                if (!value)
                    throw py::type_error("expected a matrix, got None");
                matrices.push_back(*value);
            }
            self.setUniformArray(name, matrices.data(), matrices.size());
        }, "name"_a, "matrices"_a);
    };
    matrix_array(sf::Glsl::Mat3(sf::Transform()));
    matrix_array(sf::Glsl::Mat4(sf::Transform()));

    shader.def_property_readonly("native_handle", &Shader::getNativeHandle)
        .def_static("bind", &Shader::bind, "shader"_a)
        .def_static("is_available", &Shader::isAvailable)
        .def_static("is_geometry_available", &Shader::isGeometryAvailable);
}

void bind_drawables(py::module_& sfml)
{
    /* Transformable class. The x, y overloads are a convenience of the binding */
    using Transformable = sf::Transformable;
    py::class_<Transformable>(sfml, "Transformable", py::dynamic_attr())
        .def(py::init<>())
        .def_property("position", &Transformable::getPosition, &Transformable::setPosition)
        .def("set_position", [](Transformable& self, float x, float y) { self.setPosition({x, y}); }, "x"_a, "y"_a)
        .def_property("rotation", &Transformable::getRotation, &Transformable::setRotation)
        .def_property("scale", &Transformable::getScale, &Transformable::setScale)
        .def("set_scale", [](Transformable& self, float x, float y) { self.setScale({x, y}); }, "x"_a, "y"_a)
        .def("scale_by", &Transformable::scale, "factor"_a, "sf::Transformable::scale: scale is a property in Python")
        .def_property("origin", &Transformable::getOrigin, &Transformable::setOrigin)
        .def("set_origin", [](Transformable& self, float x, float y) { self.setOrigin({x, y}); }, "x"_a, "y"_a)
        .def("move", &Transformable::move, "offset"_a)
        .def("move", [](Transformable& self, float x, float y) { self.move({x, y}); }, "offset_x"_a, "offset_y"_a)
        .def("rotate", &Transformable::rotate, "angle"_a)
        .def_property_readonly("transform", &Transformable::getTransform, copy)
        .def_property_readonly("inverse_transform", &Transformable::getInverseTransform, copy);

    /* Shape class: can be subclassed in Python */
    using Shape = sf::Shape;
    const auto set_shape_texture = [](const py::object& self, const py::object& texture, bool reset_rect) {
        self.cast<Shape&>().setTexture(texture.cast<const sf::Texture*>(), reset_rect);
        keep_reference(self, "_texture", texture);
    };
    py::class_<Shape, PyShape, sf::Drawable, sf::Transformable>(sfml, "Shape", py::dynamic_attr(),
        "Base class of the shapes. Subclasses implement get_point_count() and get_point(index), and call update() when they change")
        .def(py::init<>())
        .def_property("texture", &Shape::getTexture, [set_shape_texture](const py::object& self, const py::object& texture) {
            set_shape_texture(self, texture, false);
        }, reference)
        .def("set_texture", set_shape_texture, "texture"_a, "reset_rect"_a = false)
        .def_property("texture_rect", [](const Shape& self) { return sf::IntRect(self.getTextureRect()); }, &Shape::setTextureRect)
        .def_property("fill_color", &Shape::getFillColor, &Shape::setFillColor)
        .def_property("outline_color", &Shape::getOutlineColor, &Shape::setOutlineColor)
        .def_property("outline_thickness", &Shape::getOutlineThickness, &Shape::setOutlineThickness)
        .def_property_readonly("point_count", &Shape::getPointCount)
        .def_property_readonly("geometric_center", &Shape::getGeometricCenter)
        .def_property_readonly("local_bounds", &Shape::getLocalBounds)
        .def_property_readonly("global_bounds", &Shape::getGlobalBounds)
        .def("get_point", [](const Shape& self, std::size_t index) {
            if (index >= self.getPointCount())
                throw py::index_error("point index out of range");
            return self.getPoint(index);
        }, "index"_a)
        .def("update", &ShapePublicist::update);

    /* CircleShape class */
    py::class_<sf::CircleShape, Shape>(sfml, "CircleShape")
        .def(py::init<float, std::size_t>(), "radius"_a = 0, "point_count"_a = 30)
        .def_property("radius", &sf::CircleShape::getRadius, &sf::CircleShape::setRadius)
        .def_property("point_count", &sf::CircleShape::getPointCount, &sf::CircleShape::setPointCount);

    /* ConvexShape class */
    py::class_<sf::ConvexShape, Shape>(sfml, "ConvexShape")
        .def(py::init<std::size_t>(), "point_count"_a = 0)
        .def_property("point_count", &sf::ConvexShape::getPointCount, &sf::ConvexShape::setPointCount)
        .def("set_point", [](sf::ConvexShape& self, std::size_t index, sf::Vector2f point) {
            if (index >= self.getPointCount())
                throw py::index_error("point index out of range");
            self.setPoint(index, point);
        }, "index"_a, "point"_a);

    /* RectangleShape class */
    py::class_<sf::RectangleShape, Shape>(sfml, "RectangleShape")
        .def(py::init<sf::Vector2f>(), "size"_a = sf::Vector2f())
        .def_property("size", &sf::RectangleShape::getSize, &sf::RectangleShape::setSize);

    /* Sprite class */
    using Sprite = sf::Sprite;
    const auto set_sprite_texture = [](const py::object& self, const py::object& texture, bool reset_rect) {
        self.cast<Sprite&>().setTexture(texture.cast<const sf::Texture&>(), reset_rect);
        keep_reference(self, "_texture", texture);
    };
    py::class_<Sprite, sf::Drawable, sf::Transformable>(sfml, "Sprite", py::dynamic_attr())
        .def(py::init<const sf::Texture&>(), "texture"_a, py::keep_alive<1, 2>())
        .def(py::init<const sf::Texture&, const sf::IntRect&>(), "texture"_a, "rectangle"_a, py::keep_alive<1, 2>())
        .def("set_texture", set_sprite_texture, "texture"_a, "reset_rect"_a = false)
        .def_property("texture", &Sprite::getTexture, [set_sprite_texture](const py::object& self, const py::object& texture) {
            set_sprite_texture(self, texture, false);
        }, reference)
        .def_property("texture_rect", [](const Sprite& self) { return sf::IntRect(self.getTextureRect()); }, &Sprite::setTextureRect)
        .def_property("color", &Sprite::getColor, &Sprite::setColor)
        .def_property_readonly("local_bounds", &Sprite::getLocalBounds)
        .def_property_readonly("global_bounds", &Sprite::getGlobalBounds);

    /* Text class */
    using Text = sf::Text;
    py::class_<Text, sf::Drawable, sf::Transformable> text(sfml, "Text", py::dynamic_attr());
    py::enum_<Text::Style>(text, "Style", py::arithmetic())
        .value("Regular", Text::Regular)
        .value("Bold", Text::Bold)
        .value("Italic", Text::Italic)
        .value("Underlined", Text::Underlined)
        .value("StrikeThrough", Text::StrikeThrough)
        .export_values();
    text.def(py::init<const sf::Font&, sf::String, unsigned int>(), "font"_a, "string"_a = "", "character_size"_a = 30, py::keep_alive<1, 2>())
        .def_property("string", [](const Text& self) { return self.getString(); }, &Text::setString)
        .def_property("font", &Text::getFont, [](const py::object& self, const py::object& font) {
            self.cast<Text&>().setFont(font.cast<const sf::Font&>());
            keep_reference(self, "_font", font);
        }, reference)
        .def_property("character_size", &Text::getCharacterSize, &Text::setCharacterSize)
        .def_property("line_spacing", &Text::getLineSpacing, &Text::setLineSpacing)
        .def_property("letter_spacing", &Text::getLetterSpacing, &Text::setLetterSpacing)
        .def_property("style", &Text::getStyle, &Text::setStyle)
        .def_property("fill_color", &Text::getFillColor, &Text::setFillColor)
        .def_property("outline_color", &Text::getOutlineColor, &Text::setOutlineColor)
        .def_property("outline_thickness", &Text::getOutlineThickness, &Text::setOutlineThickness)
        .def("find_character_pos", &Text::findCharacterPos, "index"_a)
        .def_property_readonly("local_bounds", &Text::getLocalBounds)
        .def_property_readonly("global_bounds", &Text::getGlobalBounds);

    /* VertexArray class */
    using VertexArray = sf::VertexArray;
    const auto check_index = [](const VertexArray& self, std::ptrdiff_t index) {
        const auto count = static_cast<std::ptrdiff_t>(self.getVertexCount());
        if (index < 0)
            index += count;
        if (index < 0 || index >= count)
            throw py::index_error("vertex index out of range");
        return static_cast<std::size_t>(index);
    };
    const auto assign = [](VertexArray& self, const py::object& vertices) {
        const auto values = to_vertices(vertices);
        self.resize(values.size());
        for (std::size_t i = 0; i < values.size(); ++i)
            self[i] = values[i];
    };
    py::class_<VertexArray, sf::Drawable>(sfml, "VertexArray")
        .def(py::init<>())
        .def(py::init<sf::PrimitiveType, std::size_t>(), "type"_a, "vertex_count"_a = 0)
        .def(py::init([assign](sf::PrimitiveType type, const py::object& vertices) {
            VertexArray array(type);
            assign(array, vertices);
            return array;
        }), "type"_a, "vertices"_a)
        .def_property_readonly("vertex_count", &VertexArray::getVertexCount)
        .def("__len__", &VertexArray::getVertexCount)
        .def("__setitem__", [check_index](VertexArray& self, std::ptrdiff_t index, const sf::Vertex& vertex) {
            self[check_index(self, index)] = vertex;
        }, "index"_a, "vertex"_a)
        // A copy: a reference would dangle when the array is resized
        .def("__getitem__", [check_index](const VertexArray& self, std::ptrdiff_t index) {
            return sf::Vertex(self[check_index(self, index)]);
        }, "index"_a)
        .def("assign", assign, "vertices"_a, "Replace all the vertices with a sequence of Vertex, or a buffer of 20 bytes per vertex")
        .def("to_bytes", [](const VertexArray& self) {
            const std::size_t count = self.getVertexCount();
            return to_bytes(count ? &self[0] : nullptr, count * sizeof(sf::Vertex));
        })
        .def("clear", &VertexArray::clear)
        .def("resize", &VertexArray::resize, "vertex_count"_a)
        .def("append", &VertexArray::append, "vertex"_a)
        .def_property("primitive_type", &VertexArray::getPrimitiveType, &VertexArray::setPrimitiveType)
        .def_property_readonly("bounds", &VertexArray::getBounds);

    /* VertexBuffer class */
    using VertexBuffer = sf::VertexBuffer;
    py::class_<VertexBuffer, sf::Drawable> vertex_buffer(sfml, "VertexBuffer");
    py::enum_<VertexBuffer::Usage>(vertex_buffer, "Usage")
        .value("Stream", VertexBuffer::Usage::Stream)
        .value("Dynamic", VertexBuffer::Usage::Dynamic)
        .value("Static", VertexBuffer::Usage::Static)
        .export_values();
    vertex_buffer.def(py::init<>())
        .def(py::init<sf::PrimitiveType>(), "type"_a)
        .def(py::init<VertexBuffer::Usage>(), "usage"_a)
        .def(py::init<sf::PrimitiveType, VertexBuffer::Usage>(), "type"_a, "usage"_a)
        .def(py::init<const VertexBuffer&>(), "copy"_a)
        .def("create", &VertexBuffer::create, "vertex_count"_a)
        .def_property_readonly("vertex_count", &VertexBuffer::getVertexCount)
        .def("update", py::overload_cast<const VertexBuffer&>(&VertexBuffer::update), "vertex_buffer"_a)
        .def("update", [](VertexBuffer& self, const py::object& vertices, unsigned int offset) {
            const auto values = to_vertices(vertices);
            return self.update(values.data(), values.size(), offset);
        }, "vertices"_a, "offset"_a = 0, "Update from a sequence of Vertex, or a buffer of 20 bytes per vertex")
        .def("swap", &VertexBuffer::swap, "right"_a)
        .def_property_readonly("native_handle", &VertexBuffer::getNativeHandle)
        .def_property("primitive_type", &VertexBuffer::getPrimitiveType, &VertexBuffer::setPrimitiveType)
        .def_property("usage", &VertexBuffer::getUsage, &VertexBuffer::setUsage)
        .def_static("bind", &VertexBuffer::bind, "vertex_buffer"_a)
        .def_static("is_available", &VertexBuffer::isAvailable);
}

void bind_targets(py::module_& sfml, py::class_<sf::Drawable, PyDrawable>& drawable)
{
    /* RenderStates class */
    using RenderStates = sf::RenderStates;
    py::class_<RenderStates> states(sfml, "RenderStates", py::dynamic_attr());
    states.def(py::init<>())
        .def(py::init<const sf::BlendMode&>(), "blend_mode"_a)
        .def(py::init<const sf::StencilMode&>(), "stencil_mode"_a)
        .def(py::init<const sf::Transform&>(), "transform"_a)
        .def(py::init<const sf::Texture*>(), py::arg("texture").none(false), py::keep_alive<1, 2>())
        .def(py::init<const sf::Shader*>(), py::arg("shader").none(false), py::keep_alive<1, 2>())
        .def(py::init<const RenderStates&>(), "copy"_a, py::keep_alive<1, 2>())
        .def(py::init<const sf::BlendMode&, const sf::StencilMode&, const sf::Transform&, sf::CoordinateType, const sf::Texture*, const sf::Shader*>(),
             py::kw_only(), "blend_mode"_a = sf::BlendAlpha, "stencil_mode"_a = sf::StencilMode(), "transform"_a = sf::Transform(),
             "coordinate_type"_a = sf::CoordinateType::Pixels, "texture"_a = py::none(), "shader"_a = py::none(),
             py::keep_alive<1, 6>(), py::keep_alive<1, 7>())
        .def_readwrite("blend_mode", &RenderStates::blendMode)
        .def_readwrite("stencil_mode", &RenderStates::stencilMode)
        .def_readwrite("transform", &RenderStates::transform)
        .def_readwrite("coordinate_type", &RenderStates::coordinateType)
        .def_property("texture", [](const RenderStates& self) { return self.texture; }, [](const py::object& self, const py::object& texture) {
            self.cast<RenderStates&>().texture = texture.cast<const sf::Texture*>();
            keep_reference(self, "_texture", texture);
        }, reference)
        .def_property("shader", [](const RenderStates& self) { return self.shader; }, [](const py::object& self, const py::object& shader) {
            self.cast<RenderStates&>().shader = shader.cast<const sf::Shader*>();
            keep_reference(self, "_shader", shader);
        }, reference);
    py::implicitly_convertible<sf::BlendMode, RenderStates>();
    py::implicitly_convertible<sf::StencilMode, RenderStates>();
    py::implicitly_convertible<sf::Transform, RenderStates>();
    py::implicitly_convertible<sf::Texture, RenderStates>();
    py::implicitly_convertible<sf::Shader, RenderStates>();

    /* RenderTarget class */
    using RenderTarget = sf::RenderTarget;
    py::class_<RenderTarget>(sfml, "RenderTarget")
        .def("clear", [](RenderTarget& self, sf::Color color, std::optional<unsigned int> stencil_value) {
            if (stencil_value)
                self.clear(color, *stencil_value);
            else
                self.clear(color);
        }, "color"_a = sf::Color::Black, "stencil_value"_a = py::none())
        .def("clear_stencil", [](RenderTarget& self, unsigned int value) { self.clearStencil(value); }, "stencil_value"_a)
        .def_property("view", [](const RenderTarget& self) { return sf::View(self.getView()); }, &RenderTarget::setView,
                      "A copy of the current view: set it again after changing it")
        .def_property_readonly("default_view", [](const RenderTarget& self) { return sf::View(self.getDefaultView()); })
        .def("get_viewport", &RenderTarget::getViewport, "view"_a)
        .def("get_scissor", &RenderTarget::getScissor, "view"_a)
        .def("map_pixel_to_coords", py::overload_cast<sf::Vector2i>(&RenderTarget::mapPixelToCoords, py::const_), "point"_a)
        .def("map_pixel_to_coords", py::overload_cast<sf::Vector2i, const sf::View&>(&RenderTarget::mapPixelToCoords, py::const_), "point"_a, "view"_a)
        .def("map_coords_to_pixel", py::overload_cast<sf::Vector2f>(&RenderTarget::mapCoordsToPixel, py::const_), "point"_a)
        .def("map_coords_to_pixel", py::overload_cast<sf::Vector2f, const sf::View&>(&RenderTarget::mapCoordsToPixel, py::const_), "point"_a, "view"_a)
        .def("draw", [](RenderTarget& self, const sf::Drawable& drawable, const RenderStates& states) { self.draw(drawable, states); },
             "drawable"_a, "states"_a = RenderStates())
        .def("draw", [](RenderTarget& self, const sf::VertexBuffer& buffer, std::size_t first, std::size_t count, const RenderStates& states) {
            self.draw(buffer, first, count, states);
        }, "vertex_buffer"_a, "first_vertex"_a, "vertex_count"_a, "states"_a = RenderStates())
        .def("draw", [](RenderTarget& self, const py::object& vertices, sf::PrimitiveType type, const RenderStates& states) {
            const auto values = to_vertices(vertices);
            self.draw(values.data(), values.size(), type, states);
        }, "vertices"_a, "type"_a, "states"_a = RenderStates(), "Draw a sequence of Vertex, or a buffer of 20 bytes per vertex")
        .def_property_readonly("size", &RenderTarget::getSize)
        .def_property_readonly("srgb", &RenderTarget::isSrgb)
        .def("set_active", &RenderTarget::setActive, "active"_a = true)
        .def("push_gl_states", &RenderTarget::pushGLStates)
        .def("pop_gl_states", &RenderTarget::popGLStates)
        .def("reset_gl_states", &RenderTarget::resetGLStates);

    /* RenderWindow class */
    using RenderWindow = sf::RenderWindow;
    py::class_<RenderWindow, sf::Window, RenderTarget>(sfml, "RenderWindow", py::dynamic_attr())
        .def(py::init<>())
        .def(py::init<sf::VideoMode, const sf::String&, sf::State, const sf::ContextSettings&>(),
             "mode"_a, "title"_a, "state"_a, "settings"_a = sf::ContextSettings())
        .def(py::init<sf::VideoMode, const sf::String&, std::uint32_t, sf::State, const sf::ContextSettings&>(),
             "mode"_a, "title"_a, "style"_a = std::uint32_t{sf::Style::Default}, "state"_a = sf::State::Windowed,
             "settings"_a = sf::ContextSettings())
        .def(py::init([](std::uintptr_t handle, const sf::ContextSettings& settings) {
            return std::make_unique<RenderWindow>((sf::WindowHandle)handle, settings);
        }), "handle"_a, "settings"_a = sf::ContextSettings())
        .def_property("size", &RenderWindow::getSize, [](RenderWindow& self, sf::Vector2u size) { self.setSize(size); })
        .def_property_readonly("srgb", &RenderWindow::isSrgb)
        .def("set_active", &RenderWindow::setActive, "active"_a = true)
        .def("set_icon", py::overload_cast<const sf::Image&>(&RenderWindow::setIcon), "icon"_a)
        .def("set_icon", [](RenderWindow& self, sf::Vector2u size, const py::object& pixels) {
            self.setIcon(size, Pixels(pixels, size).data());
        }, "size"_a, "pixels"_a);

    /* RenderTexture class */
    using RenderTexture = sf::RenderTexture;
    py::class_<RenderTexture, RenderTarget>(sfml, "RenderTexture")
        .def(py::init<>())
        .def(py::init<sf::Vector2u, const sf::ContextSettings&>(), "size"_a, "settings"_a = sf::ContextSettings())
        .def("resize", &RenderTexture::resize, "size"_a, "settings"_a = sf::ContextSettings())
        .def_static("get_maximum_anti_aliasing_level", &RenderTexture::getMaximumAntiAliasingLevel)
        .def_property("smooth", &RenderTexture::isSmooth, &RenderTexture::setSmooth)
        .def_property("repeated", &RenderTexture::isRepeated, &RenderTexture::setRepeated)
        .def("generate_mipmap", &RenderTexture::generateMipmap)
        .def("display", &RenderTexture::display)
        .def_property_readonly("texture", &RenderTexture::getTexture, reference_internal);

    drawable.def(py::init<>());
}
} // namespace

void bind_graphics(py::module_& sfml)
{
    py::class_<sf::Drawable, PyDrawable> drawable(sfml, "Drawable", py::dynamic_attr(),
        "Base class of what can be drawn. Subclasses implement draw(target, states)");
    bind_values(sfml);
    bind_resources(sfml);
    bind_drawables(sfml);
    bind_targets(sfml, drawable);
}

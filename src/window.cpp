#include "pysfml11.hpp"

#include <type_traits>

namespace
{
// These are namespaces in SFML, and classes in Python: this allows static properties
struct ClipboardTag {};
struct MouseTag {};
struct KeyboardTag {};
struct JoystickTag {};
struct TouchTag {};
struct SensorTag {};
struct VulkanTag {};

// sf::Event is a variant. In Python, each type of event is a class which inherits from Event.
struct PyEvent {};
template <typename T>
struct EventOf : PyEvent, T
{
    explicit EventOf(const T& event) : T(event) {}
};

py::object to_python(const std::optional<sf::Event>& event)
{
    if (!event)
        return py::none();
    return event->visit([](const auto& data) {
        return py::cast(EventOf<std::decay_t<decltype(data)>>(data));
    });
}

std::string py_repr(const py::handle& value)
{
    return py::repr(value).cast<std::string>();
}

// Binds a type of event, with a constructor taking all its fields
template <typename T, typename... Fields>
void bind_event(py::handle event, const char* name, std::pair<const char*, Fields T::*>... fields)
{
    using Event = EventOf<T>;
    py::class_<Event, PyEvent> cls(event, name);
    cls.def(py::init([](Fields... values) { return Event(T{values...}); }), py::arg_v(fields.first, Fields{})...);
    (cls.def_property_readonly(fields.first, [member = fields.second](const Event& self) { return self.*member; }), ...);
    cls.attr("__match_args__") = py::make_tuple(fields.first...);
    cls.def("__repr__", [name = std::string(name), fields...](const Event& self) {
        std::string text = "<pysfml11.Event." + name;
        ((text += std::string(" ") + fields.first + "=" + py_repr(py::cast(self.*(fields.second)))), ...);
        return text + ">";
    });
}

template <typename T, typename Field>
std::pair<const char*, Field T::*> field(const char* name, Field T::*member)
{
    return {name, member};
}

void bind_events(py::module_& sfml)
{
    py::class_<PyEvent> event(sfml, "Event", "Base class of the events: use isinstance or match to tell them apart");

    using E = sf::Event;
    bind_event<E::Closed>(event, "Closed");
    bind_event<E::Resized>(event, "Resized", field("size", &E::Resized::size));
    bind_event<E::FocusLost>(event, "FocusLost");
    bind_event<E::FocusGained>(event, "FocusGained");
    bind_event<E::MouseWheelScrolled>(event, "MouseWheelScrolled", field("wheel", &E::MouseWheelScrolled::wheel),
                                      field("delta", &E::MouseWheelScrolled::delta), field("position", &E::MouseWheelScrolled::position));
    bind_event<E::MouseButtonPressed>(event, "MouseButtonPressed", field("button", &E::MouseButtonPressed::button),
                                      field("position", &E::MouseButtonPressed::position));
    bind_event<E::MouseButtonReleased>(event, "MouseButtonReleased", field("button", &E::MouseButtonReleased::button),
                                       field("position", &E::MouseButtonReleased::position));
    bind_event<E::MouseMoved>(event, "MouseMoved", field("position", &E::MouseMoved::position));
    bind_event<E::MouseMovedRaw>(event, "MouseMovedRaw", field("delta", &E::MouseMovedRaw::delta));
    bind_event<E::MouseEntered>(event, "MouseEntered");
    bind_event<E::MouseLeft>(event, "MouseLeft");
    bind_event<E::JoystickButtonPressed>(event, "JoystickButtonPressed", field("joystick_id", &E::JoystickButtonPressed::joystickId),
                                         field("button", &E::JoystickButtonPressed::button));
    bind_event<E::JoystickButtonReleased>(event, "JoystickButtonReleased", field("joystick_id", &E::JoystickButtonReleased::joystickId),
                                          field("button", &E::JoystickButtonReleased::button));
    bind_event<E::JoystickMoved>(event, "JoystickMoved", field("joystick_id", &E::JoystickMoved::joystickId),
                                 field("axis", &E::JoystickMoved::axis), field("position", &E::JoystickMoved::position));
    bind_event<E::JoystickConnected>(event, "JoystickConnected", field("joystick_id", &E::JoystickConnected::joystickId));
    bind_event<E::JoystickDisconnected>(event, "JoystickDisconnected", field("joystick_id", &E::JoystickDisconnected::joystickId));
    bind_event<E::TouchBegan>(event, "TouchBegan", field("finger", &E::TouchBegan::finger), field("position", &E::TouchBegan::position));
    bind_event<E::TouchMoved>(event, "TouchMoved", field("finger", &E::TouchMoved::finger), field("position", &E::TouchMoved::position));
    bind_event<E::TouchEnded>(event, "TouchEnded", field("finger", &E::TouchEnded::finger), field("position", &E::TouchEnded::position));
    bind_event<E::SensorChanged>(event, "SensorChanged", field("type", &E::SensorChanged::type), field("value", &E::SensorChanged::value));

    const auto bind_key_event = [&](auto tag, const char* name) {
        using T = decltype(tag);
        bind_event<T>(event, name, field("code", &T::code), field("scancode", &T::scancode), field("alt", &T::alt),
                      field("control", &T::control), field("shift", &T::shift), field("system", &T::system));
    };
    bind_key_event(E::KeyPressed{}, "KeyPressed");
    bind_key_event(E::KeyReleased{}, "KeyReleased");

    // The character is a str in Python, not a code point
    using Text = EventOf<E::TextEntered>;
    const auto character = [](const Text& self) {
        return py::reinterpret_steal<py::object>(PyUnicode_FromOrdinal(static_cast<int>(self.unicode)));
    };
    py::class_<Text, PyEvent> text(event, "TextEntered");
    text.def(py::init([](char32_t unicode) { return Text(E::TextEntered{unicode}); }), "unicode"_a)
        .def_property_readonly("unicode", character)
        .def("__repr__", [character](const Text& self) {
            return "<pysfml11.Event.TextEntered unicode=" + py_repr(character(self)) + ">";
        });
    text.attr("__match_args__") = py::make_tuple("unicode");
}

void bind_inputs(py::module_& sfml)
{
    /* Mouse */
    py::class_<MouseTag> mouse(sfml, "Mouse");
    py::enum_<sf::Mouse::Button>(mouse, "Button")
        .value("Left", sf::Mouse::Button::Left)
        .value("Right", sf::Mouse::Button::Right)
        .value("Middle", sf::Mouse::Button::Middle)
        .value("Extra1", sf::Mouse::Button::Extra1)
        .value("Extra2", sf::Mouse::Button::Extra2);
    py::enum_<sf::Mouse::Wheel>(mouse, "Wheel")
        .value("Vertical", sf::Mouse::Wheel::Vertical)
        .value("Horizontal", sf::Mouse::Wheel::Horizontal);
    mouse.attr("ButtonCount") = sf::Mouse::ButtonCount;
    mouse.def_static("is_button_pressed", &sf::Mouse::isButtonPressed, "button"_a)
        .def_property_static("position",
            [](const py::object&) { return sf::Mouse::getPosition(); },
            [](const py::object&, sf::Vector2i position) { sf::Mouse::setPosition(position); })
        .def_static("get_position", [] { return sf::Mouse::getPosition(); })
        .def_static("get_position", [](const sf::WindowBase& window) { return sf::Mouse::getPosition(window); }, "relative_to"_a)
        .def_static("set_position", [](sf::Vector2i position) { sf::Mouse::setPosition(position); }, "position"_a)
        .def_static("set_position", [](sf::Vector2i position, const sf::WindowBase& window) {
            sf::Mouse::setPosition(position, window);
        }, "position"_a, "relative_to"_a);

    /* Keyboard */
    py::class_<KeyboardTag> keyboard(sfml, "Keyboard");
    using Key = sf::Keyboard::Key;
    using Scan = sf::Keyboard::Scan;
    #define K(name) .value(#name, Key::name)
    py::enum_<Key>(keyboard, "Key")
        K(Unknown) K(A) K(B) K(C) K(D) K(E) K(F) K(G) K(H) K(I) K(J) K(K) K(L) K(M) K(N) K(O) K(P) K(Q) K(R) K(S) K(T) K(U)
        K(V) K(W) K(X) K(Y) K(Z) K(Num0) K(Num1) K(Num2) K(Num3) K(Num4) K(Num5) K(Num6) K(Num7) K(Num8) K(Num9) K(Escape)
        K(LControl) K(LShift) K(LAlt) K(LSystem) K(RControl) K(RShift) K(RAlt) K(RSystem) K(Menu) K(LBracket) K(RBracket)
        K(Semicolon) K(Comma) K(Period) K(Apostrophe) K(Slash) K(Backslash) K(Grave) K(Equal) K(Hyphen) K(Space) K(Enter)
        K(Backspace) K(Tab) K(PageUp) K(PageDown) K(End) K(Home) K(Insert) K(Delete) K(Add) K(Subtract) K(Multiply) K(Divide)
        K(Left) K(Right) K(Up) K(Down) K(Numpad0) K(Numpad1) K(Numpad2) K(Numpad3) K(Numpad4) K(Numpad5) K(Numpad6) K(Numpad7)
        K(Numpad8) K(Numpad9) K(F1) K(F2) K(F3) K(F4) K(F5) K(F6) K(F7) K(F8) K(F9) K(F10) K(F11) K(F12) K(F13) K(F14) K(F15)
        K(Pause);
    #undef K
    #define S(name) .value(#name, Scan::name)
    py::enum_<Scan>(keyboard, "Scan")
        S(Unknown) S(A) S(B) S(C) S(D) S(E) S(F) S(G) S(H) S(I) S(J) S(K) S(L) S(M) S(N) S(O) S(P) S(Q) S(R) S(S) S(T) S(U)
        S(V) S(W) S(X) S(Y) S(Z) S(Num1) S(Num2) S(Num3) S(Num4) S(Num5) S(Num6) S(Num7) S(Num8) S(Num9) S(Num0) S(Enter)
        S(Escape) S(Backspace) S(Tab) S(Space) S(Hyphen) S(Equal) S(LBracket) S(RBracket) S(Backslash) S(Semicolon)
        S(Apostrophe) S(Grave) S(Comma) S(Period) S(Slash) S(F1) S(F2) S(F3) S(F4) S(F5) S(F6) S(F7) S(F8) S(F9) S(F10) S(F11)
        S(F12) S(F13) S(F14) S(F15) S(F16) S(F17) S(F18) S(F19) S(F20) S(F21) S(F22) S(F23) S(F24) S(CapsLock) S(PrintScreen)
        S(ScrollLock) S(Pause) S(Insert) S(Home) S(PageUp) S(Delete) S(End) S(PageDown) S(Right) S(Left) S(Down) S(Up)
        S(NumLock) S(NumpadDivide) S(NumpadMultiply) S(NumpadMinus) S(NumpadPlus) S(NumpadEqual) S(NumpadEnter)
        S(NumpadDecimal) S(Numpad1) S(Numpad2) S(Numpad3) S(Numpad4) S(Numpad5) S(Numpad6) S(Numpad7) S(Numpad8) S(Numpad9)
        S(Numpad0) S(NonUsBackslash) S(Application) S(Execute) S(ModeChange) S(Help) S(Menu) S(Select) S(Redo) S(Undo) S(Cut)
        S(Copy) S(Paste) S(VolumeMute) S(VolumeUp) S(VolumeDown) S(MediaPlayPause) S(MediaStop) S(MediaNextTrack)
        S(MediaPreviousTrack) S(LControl) S(LShift) S(LAlt) S(LSystem) S(RControl) S(RShift) S(RAlt) S(RSystem) S(Back)
        S(Forward) S(Refresh) S(Stop) S(Search) S(Favorites) S(HomePage) S(LaunchApplication1) S(LaunchApplication2)
        S(LaunchMail) S(LaunchMediaSelect);
    #undef S
    keyboard.attr("Scancode") = keyboard.attr("Scan");
    keyboard.attr("KeyCount") = sf::Keyboard::KeyCount;
    keyboard.attr("ScancodeCount") = sf::Keyboard::ScancodeCount;
    keyboard.def_static("is_key_pressed", py::overload_cast<Key>(&sf::Keyboard::isKeyPressed), "key"_a)
        .def_static("is_key_pressed", py::overload_cast<Scan>(&sf::Keyboard::isKeyPressed), "code"_a)
        .def_static("localize", &sf::Keyboard::localize, "code"_a)
        .def_static("delocalize", &sf::Keyboard::delocalize, "key"_a)
        .def_static("get_description", &sf::Keyboard::getDescription, "code"_a)
        .def_static("set_virtual_keyboard_visible", &sf::Keyboard::setVirtualKeyboardVisible, "visible"_a);

    /* Joystick */
    py::class_<JoystickTag> joystick(sfml, "Joystick");
    py::enum_<sf::Joystick::Axis>(joystick, "Axis")
        .value("X", sf::Joystick::Axis::X)
        .value("Y", sf::Joystick::Axis::Y)
        .value("Z", sf::Joystick::Axis::Z)
        .value("R", sf::Joystick::Axis::R)
        .value("U", sf::Joystick::Axis::U)
        .value("V", sf::Joystick::Axis::V)
        .value("PovX", sf::Joystick::Axis::PovX)
        .value("PovY", sf::Joystick::Axis::PovY);
    py::class_<sf::Joystick::Identification>(joystick, "Identification")
        .def(py::init<>())
        .def_property_readonly("name", [](const sf::Joystick::Identification& self) { return self.name; })
        .def_readonly("vendor_id", &sf::Joystick::Identification::vendorId)
        .def_readonly("product_id", &sf::Joystick::Identification::productId);
    joystick.attr("Count") = sf::Joystick::Count;
    joystick.attr("ButtonCount") = sf::Joystick::ButtonCount;
    joystick.attr("AxisCount") = sf::Joystick::AxisCount;
    // SFML does not check the index of the joystick
    const auto check = [](unsigned int id) {
        if (id >= sf::Joystick::Count)
            throw py::index_error("the joystick must be between 0 and " + std::to_string(sf::Joystick::Count - 1));
        return id;
    };
    joystick.def_static("is_connected", [check](unsigned int id) { return sf::Joystick::isConnected(check(id)); }, "joystick"_a)
        .def_static("get_button_count", [check](unsigned int id) { return sf::Joystick::getButtonCount(check(id)); }, "joystick"_a)
        .def_static("has_axis", [check](unsigned int id, sf::Joystick::Axis axis) { return sf::Joystick::hasAxis(check(id), axis); }, "joystick"_a, "axis"_a)
        .def_static("is_button_pressed", [check](unsigned int id, unsigned int button) {
            if (button >= sf::Joystick::ButtonCount)
                throw py::index_error("the button must be between 0 and " + std::to_string(sf::Joystick::ButtonCount - 1));
            return sf::Joystick::isButtonPressed(check(id), button);
        }, "joystick"_a, "button"_a)
        .def_static("get_axis_position", [check](unsigned int id, sf::Joystick::Axis axis) { return sf::Joystick::getAxisPosition(check(id), axis); }, "joystick"_a, "axis"_a)
        .def_static("get_identification", [check](unsigned int id) { return sf::Joystick::getIdentification(check(id)); }, "joystick"_a)
        .def_static("update", &sf::Joystick::update);

    /* Touch */
    py::class_<TouchTag>(sfml, "Touch")
        .def_static("is_down", &sf::Touch::isDown, "finger"_a)
        .def_static("get_position", py::overload_cast<unsigned int>(&sf::Touch::getPosition), "finger"_a)
        .def_static("get_position", py::overload_cast<unsigned int, const sf::WindowBase&>(&sf::Touch::getPosition), "finger"_a, "relative_to"_a);

    /* Sensor */
    py::class_<SensorTag> sensor(sfml, "Sensor");
    py::enum_<sf::Sensor::Type>(sensor, "Type")
        .value("Accelerometer", sf::Sensor::Type::Accelerometer)
        .value("Gyroscope", sf::Sensor::Type::Gyroscope)
        .value("Magnetometer", sf::Sensor::Type::Magnetometer)
        .value("Gravity", sf::Sensor::Type::Gravity)
        .value("UserAcceleration", sf::Sensor::Type::UserAcceleration)
        .value("Orientation", sf::Sensor::Type::Orientation);
    sensor.attr("Count") = sf::Sensor::Count;
    sensor.def_static("is_available", &sf::Sensor::isAvailable, "sensor"_a)
        .def_static("set_enabled", &sf::Sensor::setEnabled, "sensor"_a, "enabled"_a)
        .def_static("get_value", &sf::Sensor::getValue, "sensor"_a);

    /* Clipboard */
    py::class_<ClipboardTag>(sfml, "Clipboard")
        .def_property_static("string",
            [](const py::object&) { return sf::Clipboard::getString(); },
            [](const py::object&, const sf::String& text) { sf::Clipboard::setString(text); });
}

template <typename Pointer>
std::uintptr_t to_address(Pointer pointer)
{
    return reinterpret_cast<std::uintptr_t>(pointer);
}

// Window handles are integers or pointers, depending on the platform
sf::WindowHandle to_handle(std::uintptr_t handle)
{
    return (sf::WindowHandle)handle;
}
} // namespace

void bind_window(py::module_& sfml)
{
    /* ContextSettings class */
    py::class_<sf::ContextSettings> context_settings(sfml, "ContextSettings");
    py::enum_<sf::ContextSettings::Attribute>(context_settings, "Attribute", py::arithmetic())
        .value("Default", sf::ContextSettings::Default)
        .value("Core", sf::ContextSettings::Core)
        .value("Debug", sf::ContextSettings::Debug)
        .export_values();
    context_settings
        .def(py::init([](unsigned int depth, unsigned int stencil, unsigned int anti_aliasing, unsigned int major, unsigned int minor,
                         std::uint32_t attributes, bool srgb) {
            return sf::ContextSettings{depth, stencil, anti_aliasing, major, minor, attributes, srgb};
        }), "depth_bits"_a = 0, "stencil_bits"_a = 0, "anti_aliasing_level"_a = 0, "major_version"_a = 1, "minor_version"_a = 1,
            "attribute_flags"_a = 0, "s_rgb_capable"_a = false)
        .def_readwrite("depth_bits", &sf::ContextSettings::depthBits)
        .def_readwrite("stencil_bits", &sf::ContextSettings::stencilBits)
        .def_readwrite("anti_aliasing_level", &sf::ContextSettings::antiAliasingLevel)
        .def_readwrite("major_version", &sf::ContextSettings::majorVersion)
        .def_readwrite("minor_version", &sf::ContextSettings::minorVersion)
        .def_readwrite("attribute_flags", &sf::ContextSettings::attributeFlags)
        .def_readwrite("s_rgb_capable", &sf::ContextSettings::sRgbCapable)
        .def("__repr__", [](const sf::ContextSettings& self) {
            std::ostringstream stream;
            stream << "<pysfml11.ContextSettings depth_bits=" << self.depthBits << " stencil_bits=" << self.stencilBits
                   << " anti_aliasing_level=" << self.antiAliasingLevel << " major_version=" << self.majorVersion
                   << " minor_version=" << self.minorVersion << " attribute_flags=" << self.attributeFlags
                   << " s_rgb_capable=" << bool_repr(self.sRgbCapable) << ">";
            return stream.str();
        });

    /* Context class */
    py::class_<sf::Context>(sfml, "Context")
        .def(py::init<>())
        .def(py::init<const sf::ContextSettings&, sf::Vector2u>(), "settings"_a, "size"_a)
        .def("set_active", &sf::Context::setActive, "active"_a)
        .def_property_readonly("settings", &sf::Context::getSettings, py::return_value_policy::copy)
        .def_static("is_extension_available", &sf::Context::isExtensionAvailable, "name"_a)
        .def_static("get_function", [](const char* name) { return to_address(sf::Context::getFunction(name)); }, "name"_a,
                    "The address of an OpenGL function, 0 if it is not available")
        .def_static("get_active_context", &sf::Context::getActiveContext, py::return_value_policy::reference)
        .def_static("get_active_context_id", &sf::Context::getActiveContextId);

    /* VideoMode class */
    py::class_<sf::VideoMode> video_mode(sfml, "VideoMode");
    video_mode.def(py::init<>())
        .def(py::init<sf::Vector2u, unsigned int>(), "size"_a, "bits_per_pixel"_a = 32)
        .def("is_valid", &sf::VideoMode::isValid)
        .def_static("get_desktop_mode", &sf::VideoMode::getDesktopMode)
        .def_static("get_fullscreen_modes", &sf::VideoMode::getFullscreenModes)
        .def_readwrite("size", &sf::VideoMode::size)
        .def_readwrite("bits_per_pixel", &sf::VideoMode::bitsPerPixel)
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def(py::self < py::self)
        .def(py::self > py::self)
        .def(py::self <= py::self)
        .def(py::self >= py::self)
        .def("__repr__", [](const sf::VideoMode& self) {
            std::ostringstream stream;
            stream << "<pysfml11.VideoMode size=(" << self.size.x << ", " << self.size.y << ") bits_per_pixel=" << self.bitsPerPixel << ">";
            return stream.str();
        });
    add_copy(video_mode);

    /* Cursor class */
    py::class_<sf::Cursor> cursor(sfml, "Cursor");
    using Type = sf::Cursor::Type;
    py::enum_<Type>(cursor, "Type")
        .value("Arrow", Type::Arrow)
        .value("ArrowWait", Type::ArrowWait)
        .value("Wait", Type::Wait)
        .value("Text", Type::Text)
        .value("Hand", Type::Hand)
        .value("SizeHorizontal", Type::SizeHorizontal)
        .value("SizeVertical", Type::SizeVertical)
        .value("SizeTopLeftBottomRight", Type::SizeTopLeftBottomRight)
        .value("SizeBottomLeftTopRight", Type::SizeBottomLeftTopRight)
        .value("SizeLeft", Type::SizeLeft)
        .value("SizeRight", Type::SizeRight)
        .value("SizeTop", Type::SizeTop)
        .value("SizeBottom", Type::SizeBottom)
        .value("SizeTopLeft", Type::SizeTopLeft)
        .value("SizeBottomRight", Type::SizeBottomRight)
        .value("SizeBottomLeft", Type::SizeBottomLeft)
        .value("SizeTopRight", Type::SizeTopRight)
        .value("SizeAll", Type::SizeAll)
        .value("Cross", Type::Cross)
        .value("Help", Type::Help)
        .value("NotAllowed", Type::NotAllowed)
        .export_values();
    cursor.def(py::init<Type>(), "type"_a)
        .def(py::init([](const py::object& pixels, sf::Vector2u size, sf::Vector2u hotspot) {
            return sf::Cursor(Pixels(pixels, size).data(), size, hotspot);
        }), "pixels"_a, "size"_a, "hotspot"_a)
        .def_static("create_from_pixels", [](const py::object& pixels, sf::Vector2u size, sf::Vector2u hotspot) {
            return sf::Cursor::createFromPixels(Pixels(pixels, size).data(), size, hotspot);
        }, "pixels"_a, "size"_a, "hotspot"_a)
        .def_static("create_from_system", &sf::Cursor::createFromSystem, "type"_a);

    // sf::Style is an unnamed enum in a namespace
    enum Style
    {
        None = sf::Style::None,
        Titlebar = sf::Style::Titlebar,
        Resize = sf::Style::Resize,
        Close = sf::Style::Close,
        Default = sf::Style::Default
    };
    py::enum_<Style>(sfml, "Style", py::arithmetic())
        .value("None_", Style::None, "No border nor title bar")   // None is a keyword in Python
        .value("Titlebar", Style::Titlebar)
        .value("Resize", Style::Resize)
        .value("Close", Style::Close)
        .value("Default", Style::Default);

    py::enum_<sf::State>(sfml, "State")
        .value("Windowed", sf::State::Windowed)
        .value("Fullscreen", sf::State::Fullscreen);

    /* WindowBase class: a window without OpenGL context */
    py::class_<sf::WindowBase> window_base(sfml, "WindowBase", py::dynamic_attr());

    bind_inputs(sfml);
    bind_events(sfml);

    window_base.def(py::init<>())
        .def(py::init<sf::VideoMode, const sf::String&, sf::State>(), "mode"_a, "title"_a, "state"_a)
        .def(py::init<sf::VideoMode, const sf::String&, std::uint32_t, sf::State>(),
             "mode"_a, "title"_a, "style"_a = std::uint32_t{sf::Style::Default}, "state"_a = sf::State::Windowed)
        .def(py::init([](std::uintptr_t handle) { return std::make_unique<sf::WindowBase>(to_handle(handle)); }), "handle"_a)
        .def("create", py::overload_cast<sf::VideoMode, const sf::String&, sf::State>(&sf::WindowBase::create), "mode"_a, "title"_a, "state"_a)
        .def("create", py::overload_cast<sf::VideoMode, const sf::String&, std::uint32_t, sf::State>(&sf::WindowBase::create),
             "mode"_a, "title"_a, "style"_a = std::uint32_t{sf::Style::Default}, "state"_a = sf::State::Windowed)
        .def("create", [](sf::WindowBase& self, std::uintptr_t handle) { self.create(to_handle(handle)); }, "handle"_a)
        .def("close", &sf::WindowBase::close)
        .def("is_open", &sf::WindowBase::isOpen)
        .def("poll_event", [](sf::WindowBase& self) { return to_python(self.pollEvent()); },
             "The next event, or None if there is no pending event")
        .def("wait_event", [](sf::WindowBase& self, sf::Time timeout) {
            std::optional<sf::Event> event;
            {
                const py::gil_scoped_release release;
                event = self.waitEvent(timeout);
            }
            return to_python(event);
        }, "timeout"_a = sf::Time::Zero, "Wait for the next event. Returns None after the timeout, if there is one")
        .def("handle_events", [](sf::WindowBase& self, const py::object& handlers) {
            const bool by_type = py::isinstance<py::dict>(handlers);
            while (true)
            {
                const py::object event = to_python(self.pollEvent());
                if (event.is_none())
                    return;
                if (!by_type)
                {
                    handlers(event);
                    continue;
                }
                const py::object handler = handlers.attr("get")(py::type::of(event));
                if (!handler.is_none())
                    handler(event);
            }
        }, "handlers"_a, "Call a function on each pending event, or the one found in a dict: {sf.Event.Closed: function, ...}")
        .def_property("position", &sf::WindowBase::getPosition, &sf::WindowBase::setPosition)
        .def_property("size", &sf::WindowBase::getSize, &sf::WindowBase::setSize)
        .def("set_minimum_size", &sf::WindowBase::setMinimumSize, "minimum_size"_a)
        .def("set_maximum_size", &sf::WindowBase::setMaximumSize, "maximum_size"_a)
        .def("set_title", &sf::WindowBase::setTitle, "title"_a)
        .def("set_icon", [](sf::WindowBase& self, sf::Vector2u size, const py::object& pixels) {
            self.setIcon(size, Pixels(pixels, size).data());
        }, "size"_a, "pixels"_a)
        .def("set_visible", &sf::WindowBase::setVisible, "visible"_a)
        .def("set_mouse_cursor_visible", &sf::WindowBase::setMouseCursorVisible, "visible"_a)
        .def("set_mouse_cursor_grabbed", &sf::WindowBase::setMouseCursorGrabbed, "grabbed"_a)
        .def("set_mouse_cursor", [](const py::object& self, const py::object& cursor) {
            self.cast<sf::WindowBase&>().setMouseCursor(cursor.cast<const sf::Cursor&>());
            keep_reference(self, "_cursor", cursor);
        }, "cursor"_a)
        .def("set_key_repeat_enabled", &sf::WindowBase::setKeyRepeatEnabled, "enabled"_a)
        .def("set_joystick_threshold", &sf::WindowBase::setJoystickThreshold, "threshold"_a)
        .def("request_focus", &sf::WindowBase::requestFocus)
        .def("has_focus", &sf::WindowBase::hasFocus)
        .def_property_readonly("native_handle", [](const sf::WindowBase& self) { return (std::uintptr_t)self.getNativeHandle(); })
        .def("create_vulkan_surface", [](sf::WindowBase& self, std::uintptr_t instance, std::uintptr_t allocator) -> std::optional<std::uintptr_t> {
            VkSurfaceKHR surface{};
            const bool created = self.createVulkanSurface(reinterpret_cast<VkInstance>(instance), surface,
                                                          reinterpret_cast<const VkAllocationCallbacks*>(allocator));
            if (!created)
                return std::nullopt;
            return (std::uintptr_t)surface;
        }, "instance"_a, "allocator"_a = 0, "The address of a new VkSurfaceKHR, or None");

    /* Window class */
    py::class_<sf::Window, sf::WindowBase>(sfml, "Window")
        .def(py::init<>())
        .def(py::init<sf::VideoMode, const sf::String&, sf::State, const sf::ContextSettings&>(),
             "mode"_a, "title"_a, "state"_a, "settings"_a = sf::ContextSettings())
        .def(py::init<sf::VideoMode, const sf::String&, std::uint32_t, sf::State, const sf::ContextSettings&>(),
             "mode"_a, "title"_a, "style"_a = std::uint32_t{sf::Style::Default}, "state"_a = sf::State::Windowed,
             "settings"_a = sf::ContextSettings())
        .def(py::init([](std::uintptr_t handle, const sf::ContextSettings& settings) {
            return std::make_unique<sf::Window>(to_handle(handle), settings);
        }), "handle"_a, "settings"_a = sf::ContextSettings())
        .def("create", [](sf::Window& self, sf::VideoMode mode, const sf::String& title, sf::State state, const sf::ContextSettings& settings) {
            self.create(mode, title, state, settings);
        }, "mode"_a, "title"_a, "state"_a, "settings"_a = sf::ContextSettings())
        .def("create", [](sf::Window& self, sf::VideoMode mode, const sf::String& title, std::uint32_t style, sf::State state,
                          const sf::ContextSettings& settings) {
            self.create(mode, title, style, state, settings);
        }, "mode"_a, "title"_a, "style"_a = std::uint32_t{sf::Style::Default}, "state"_a = sf::State::Windowed,
           "settings"_a = sf::ContextSettings())
        .def("create", [](sf::Window& self, std::uintptr_t handle, const sf::ContextSettings& settings) {
            self.create(to_handle(handle), settings);
        }, "handle"_a, "settings"_a = sf::ContextSettings())
        .def_property_readonly("settings", &sf::Window::getSettings, py::return_value_policy::copy)
        .def("set_vertical_sync_enabled", &sf::Window::setVerticalSyncEnabled, "enabled"_a)
        .def("set_framerate_limit", &sf::Window::setFramerateLimit, "limit"_a)
        .def("set_active", &sf::Window::setActive, "active"_a = true)
        .def("display", &sf::Window::display, nogil());

    /* Vulkan */
    py::class_<VulkanTag>(sfml, "Vulkan")
        .def_static("is_available", &sf::Vulkan::isAvailable, "require_graphics"_a = true)
        .def_static("get_function", [](const char* name) { return to_address(sf::Vulkan::getFunction(name)); }, "name"_a)
        .def_static("get_graphics_required_instance_extensions", &sf::Vulkan::getGraphicsRequiredInstanceExtensions);
}

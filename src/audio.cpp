#include "pysfml11.hpp"

#include <algorithm>
#include <memory>
#include <mutex>
#include <set>

// SFML plays and records from its own threads, which wait for the GIL when they call Python code.
// Everything here which could wait for these threads must release the GIL, or it would deadlock:
// that's why most of the functions and properties of this file are `nogil`.

namespace
{
struct ListenerTag {};
struct PlaybackDeviceTag {};
struct SoundFileFactoryTag {};

// The sounds and recorders which have been started, to stop them before the interpreter exits
template <typename T>
class Started
{
public:
    void add(T* object)
    {
        const std::lock_guard lock(m_mutex);
        m_objects.insert(object);
    }
    void remove(T* object)
    {
        const std::lock_guard lock(m_mutex);
        m_objects.erase(object);
    }
    void stop_all()
    {
        std::set<T*> objects;
        {
            const std::lock_guard lock(m_mutex);
            objects.swap(m_objects);
        }
        for (T* object : objects)
            object->stop();
    }
    static Started& instance()
    {
        static Started* started = new Started;   // never destroyed: used until the very end
        return *started;
    }

private:
    std::mutex m_mutex;
    std::set<T*> m_objects;
};
using StartedSounds = Started<sf::SoundSource>;
using StartedRecorders = Started<sf::SoundRecorder>;

// Destroying a sound waits for the audio thread too
struct Deleter
{
    void operator()(sf::SoundSource* source) const
    {
        const py::gil_scoped_release release;
        StartedSounds::instance().remove(source);
        delete source;
    }
    void operator()(sf::SoundRecorder* recorder) const
    {
        const py::gil_scoped_release release;
        StartedRecorders::instance().remove(recorder);
        delete recorder;
    }
};
template <typename T>
using Holder = std::unique_ptr<T, Deleter>;

template <typename Class, typename Getter, typename Setter>
void property(Class& cls, const char* name, Getter getter, Setter setter)
{
    cls.def_property(name, py::cpp_function(getter, nogil()), py::cpp_function(setter, nogil()));
}
template <typename Class, typename Getter>
void property_readonly(Class& cls, const char* name, Getter getter)
{
    cls.def_property_readonly(name, py::cpp_function(getter, nogil()));
}

// Run Python code from a thread of SFML: exceptions are printed, they can't go anywhere
template <typename Result, typename Function>
Result call_python(Result on_error, Function&& function)
{
    if (!Py_IsInitialized())
        return on_error;
    const py::gil_scoped_acquire gil;
    try
    {
        return function();
    }
    catch (py::error_already_set& error)
    {
        error.discard_as_unraisable("pysfml11 audio callback");
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        PyErr_WriteUnraisable(nullptr);
    }
    return on_error;
}

// Streams implemented in Python
class PySoundStream : public sf::SoundStream
{
public:
    PySoundStream() = default;
    ~PySoundStream() override { stop(); }
    using sf::SoundStream::initialize;

protected:
    bool onGetData(Chunk& data) override
    {
        return call_python(false, [&] {
            const py::function function = py::get_override(static_cast<const sf::SoundStream*>(this), "on_get_data");
            if (!function)
                return false;
            const py::object result = function();
            if (result.is_none())
                return false;
            m_samples = to_samples(result);
            data.samples = m_samples.data();
            data.sampleCount = m_samples.size();
            return !m_samples.empty();
        });
    }
    void onSeek(sf::Time offset) override
    {
        call_python(false, [&] {
            const py::function function = py::get_override(static_cast<const sf::SoundStream*>(this), "on_seek");
            if (function)
                function(offset);
            return true;
        });
    }
    std::optional<std::uint64_t> onLoop() override
    {
        bool overridden = false;
        const auto position = call_python(std::optional<std::uint64_t>(), [&]() -> std::optional<std::uint64_t> {
            const py::function function = py::get_override(static_cast<const sf::SoundStream*>(this), "on_loop");
            if (!function)
                return std::nullopt;
            overridden = true;
            return function().cast<std::optional<std::uint64_t>>();
        });
        return overridden ? position : sf::SoundStream::onLoop();
    }

private:
    std::vector<std::int16_t> m_samples;
};

// Recorders implemented in Python
class PySoundRecorder : public sf::SoundRecorder
{
public:
    PySoundRecorder() = default;
    ~PySoundRecorder() override { stop(); }

protected:
    bool onStart() override
    {
        return call_python(false, [&] {
            const py::function function = py::get_override(static_cast<const sf::SoundRecorder*>(this), "on_start");
            return !function || function().cast<bool>();
        });
    }
    bool onProcessSamples(const std::int16_t* samples, std::size_t count) override
    {
        return call_python(false, [&] {
            const py::function function = py::get_override(static_cast<const sf::SoundRecorder*>(this), "on_process_samples");
            if (!function)
                throw py::type_error("SoundRecorder.on_process_samples is not implemented");
            const py::object data = py::module_::import("array").attr("array")("h", to_bytes(samples, count * sizeof(std::int16_t)));
            const py::object result = function(data);
            return result.is_none() || result.cast<bool>();
        });
    }
    void onStop() override
    {
        call_python(false, [&] {
            const py::function function = py::get_override(static_cast<const sf::SoundRecorder*>(this), "on_stop");
            if (function)
                function();
            return true;
        });
    }
};

// An effect implemented in Python: function(input, output, channel_count), where input and output are
// memoryviews of floats. Returns None, or the number of (frames read, frames written).
sf::SoundSource::EffectProcessor to_effect(const py::object& function)
{
    if (function.is_none())
        return {};
    // The function is released from any thread
    const std::shared_ptr<PyObject> callback(function.inc_ref().ptr(), [](PyObject* object) {
        if (!Py_IsInitialized())
            return;
        const py::gil_scoped_acquire gil;
        Py_DECREF(object);
    });
    return [callback](const float* input, unsigned int& input_count, float* output, unsigned int& output_count, unsigned int channels) {
        const bool done = call_python(false, [&] {
            static const float nothing = 0.f;
            const auto view = [&](auto* data, unsigned int count) {
                return py::memoryview::from_buffer(data, {static_cast<py::ssize_t>(count) * channels}, {static_cast<py::ssize_t>(sizeof(float))});
            };
            const py::memoryview input_view = view(input ? input : &nothing, input ? input_count : 0);
            const py::memoryview output_view = view(output, output_count);
            const py::object result = py::handle(callback.get())(input_view, output_view, channels);
            // The buffers are not valid anymore after this call
            input_view.attr("release")();
            output_view.attr("release")();
            if (!result.is_none())
            {
                const auto [read, written] = result.cast<std::pair<unsigned int, unsigned int>>();
                input_count = std::min(read, input_count);
                output_count = std::min(written, output_count);
            }
            return true;
        });
        if (!done)
            std::fill(output, output + std::size_t{output_count} * channels, 0.f);
    };
}

using Channels = std::vector<sf::SoundChannel>;

// SFML needs to know what each channel is: guess it when it is not given
Channels channel_map(unsigned int count, const std::optional<Channels>& channels)
{
    using C = sf::SoundChannel;
    if (channels)
    {
        if (channels->size() != count)
            throw py::value_error("the channel map must have one item per channel");
        return *channels;
    }
    switch (count)
    {
        case 1: return {C::Mono};
        case 2: return {C::FrontLeft, C::FrontRight};
        case 4: return {C::FrontLeft, C::FrontRight, C::BackLeft, C::BackRight};
        case 6: return {C::FrontLeft, C::FrontRight, C::FrontCenter, C::LowFrequencyEffects, C::BackLeft, C::BackRight};
        case 8: return {C::FrontLeft, C::FrontRight, C::FrontCenter, C::LowFrequencyEffects, C::BackLeft, C::BackRight, C::SideLeft, C::SideRight};
        default: return Channels(count, C::Unspecified);
    }
}

template <typename Cone>
void bind_cone(py::handle scope)
{
    py::class_<Cone>(scope, "Cone")
        .def(py::init([](sf::Angle inner, sf::Angle outer, float gain) { return Cone{inner, outer, gain}; }),
             "inner_angle"_a = sf::Angle(), "outer_angle"_a = sf::Angle(), "outer_gain"_a = 0.f)
        .def_readwrite("inner_angle", &Cone::innerAngle)
        .def_readwrite("outer_angle", &Cone::outerAngle)
        .def_readwrite("outer_gain", &Cone::outerGain);
}

void bind_files(py::module_& sfml)
{
    /* SoundFileReader and SoundFileWriter classes, made by the factory */
    using Reader = sf::SoundFileReader;
    py::class_<Reader> reader(sfml, "SoundFileReader");
    py::class_<Reader::Info>(reader, "Info")
        .def_readonly("sample_count", &Reader::Info::sampleCount)
        .def_readonly("channel_count", &Reader::Info::channelCount)
        .def_readonly("sample_rate", &Reader::Info::sampleRate)
        .def_readonly("channel_map", &Reader::Info::channelMap);
    reader.def("open", &Reader::open, "stream"_a, py::keep_alive<1, 2>())
        .def("seek", &Reader::seek, "sample_offset"_a)
        .def("read", [](Reader& self, std::size_t max_count) {
            std::vector<std::int16_t> samples(max_count);
            samples.resize(self.read(samples.data(), max_count));
            return samples;
        }, "max_count"_a);

    using Writer = sf::SoundFileWriter;
    py::class_<Writer>(sfml, "SoundFileWriter")
        .def("open", [](Writer& self, const std::filesystem::path& filename, unsigned int rate, unsigned int count, const std::optional<Channels>& channels) {
            return self.open(filename, rate, count, channel_map(count, channels));
        }, "filename"_a, "sample_rate"_a, "channel_count"_a, "channel_map"_a = py::none())
        .def("write", [](Writer& self, const py::object& samples) {
            const auto values = to_samples(samples);
            self.write(values.data(), values.size());
        }, "samples"_a);

    py::class_<SoundFileFactoryTag>(sfml, "SoundFileFactory")
        .def_static("create_reader_from_filename", &sf::SoundFileFactory::createReaderFromFilename, "filename"_a)
        .def_static("create_reader_from_memory", [](const py::buffer& data) {
            const BytesView view(data);
            return sf::SoundFileFactory::createReaderFromMemory(view.data(), view.size());
        }, "data"_a)
        .def_static("create_reader_from_stream", &sf::SoundFileFactory::createReaderFromStream, "stream"_a)
        .def_static("create_writer_from_filename", &sf::SoundFileFactory::createWriterFromFilename, "filename"_a);

    /* InputSoundFile class */
    using Input = sf::InputSoundFile;
    py::class_<Input>(sfml, "InputSoundFile", py::dynamic_attr())
        .def(py::init<>())
        .def(py::init([](const py::bytes& data) {
            const std::string_view view = data;
            return std::make_unique<Input>(view.data(), view.size());
        }), "data"_a, py::keep_alive<1, 2>())
        .def(py::init<const std::filesystem::path&>(), "filename"_a)
        .def(py::init<sf::InputStream&>(), "stream"_a, py::keep_alive<1, 2>())
        .def("open_from_file", &Input::openFromFile, "filename"_a)
        .def("open_from_memory", [](const py::object& self, const py::bytes& data) {
            const std::string_view view = data;
            const bool opened = self.cast<Input&>().openFromMemory(view.data(), view.size());
            keep_reference(self, "_source", data);
            return opened;
        }, "data"_a)
        .def("open_from_stream", [](const py::object& self, const py::object& stream) {
            const bool opened = self.cast<Input&>().openFromStream(stream.cast<sf::InputStream&>());
            keep_reference(self, "_source", stream);
            return opened;
        }, "stream"_a)
        .def_property_readonly("sample_count", &Input::getSampleCount)
        .def_property_readonly("channel_count", &Input::getChannelCount)
        .def_property_readonly("sample_rate", &Input::getSampleRate)
        .def_property_readonly("channel_map", &Input::getChannelMap)
        .def_property_readonly("duration", &Input::getDuration)
        .def_property_readonly("time_offset", &Input::getTimeOffset)
        .def_property_readonly("sample_offset", &Input::getSampleOffset)
        .def("seek", py::overload_cast<std::uint64_t>(&Input::seek), "sample_offset"_a)
        .def("seek", py::overload_cast<sf::Time>(&Input::seek), "time_offset"_a)
        .def("read", [](Input& self, std::size_t max_count) {
            std::vector<std::int16_t> samples(max_count);
            samples.resize(self.read(samples.data(), max_count));
            return samples;
        }, "max_count"_a)
        .def("close", &Input::close);

    /* OutputSoundFile class */
    using Output = sf::OutputSoundFile;
    py::class_<Output>(sfml, "OutputSoundFile")
        .def(py::init<>())
        .def(py::init([](const std::filesystem::path& filename, unsigned int rate, unsigned int count, const std::optional<Channels>& channels) {
            return std::make_unique<Output>(filename, rate, count, channel_map(count, channels));
        }), "filename"_a, "sample_rate"_a, "channel_count"_a, "channel_map"_a = py::none())
        .def("open_from_file", [](Output& self, const std::filesystem::path& filename, unsigned int rate, unsigned int count,
                                  const std::optional<Channels>& channels) {
            return self.openFromFile(filename, rate, count, channel_map(count, channels));
        }, "filename"_a, "sample_rate"_a, "channel_count"_a, "channel_map"_a = py::none())
        .def("write", [](Output& self, const py::object& samples) {
            const auto values = to_samples(samples);
            self.write(values.data(), values.size());
        }, "samples"_a)
        .def("close", &Output::close);

    /* SoundBuffer class */
    using Buffer = sf::SoundBuffer;
    py::class_<Buffer> buffer(sfml, "SoundBuffer");
    buffer.def(py::init<>())
        .def(py::init([](const py::bytes& data) {
            const std::string_view view = data;
            return Buffer(view.data(), view.size());
        }), "data"_a)
        .def(py::init<const std::filesystem::path&>(), "filename"_a)
        .def(py::init<sf::InputStream&>(), "stream"_a)
        .def(py::init([](const py::object& samples, unsigned int count, unsigned int rate, const std::optional<Channels>& channels) {
            const auto values = to_samples(samples);
            return Buffer(values.data(), values.size(), count, rate, channel_map(count, channels));
        }), "samples"_a, "channel_count"_a, "sample_rate"_a, "channel_map"_a = py::none())
        .def("load_from_file", &Buffer::loadFromFile, "filename"_a, nogil())
        .def("load_from_memory", [](Buffer& self, const py::buffer& data) {
            const BytesView view(data);
            const py::gil_scoped_release release;
            return self.loadFromMemory(view.data(), view.size());
        }, "data"_a)
        .def("load_from_stream", &Buffer::loadFromStream, "stream"_a, nogil())
        .def("load_from_samples", [](Buffer& self, const py::object& samples, unsigned int count, unsigned int rate, const std::optional<Channels>& channels) {
            const auto values = to_samples(samples);
            const auto map = channel_map(count, channels);
            const py::gil_scoped_release release;
            return self.loadFromSamples(values.data(), values.size(), count, rate, map);
        }, "samples"_a, "channel_count"_a, "sample_rate"_a, "channel_map"_a = py::none())
        .def("save_to_file", &Buffer::saveToFile, "filename"_a)
        .def_property_readonly("samples", [](const Buffer& self) {
            return std::vector<std::int16_t>(self.getSamples(), self.getSamples() + self.getSampleCount());
        })
        .def("to_bytes", [](const Buffer& self) { return to_bytes(self.getSamples(), self.getSampleCount() * sizeof(std::int16_t)); },
             "The 16 bits samples, as bytes: much faster than the samples property")
        .def_property_readonly("sample_count", &Buffer::getSampleCount)
        .def_property_readonly("sample_rate", &Buffer::getSampleRate)
        .def_property_readonly("channel_count", &Buffer::getChannelCount)
        .def_property_readonly("channel_map", &Buffer::getChannelMap)
        .def_property_readonly("duration", &Buffer::getDuration);
    add_copy(buffer);
}

void bind_listener(py::module_& sfml)
{
    namespace L = sf::Listener;
    py::class_<ListenerTag> listener(sfml, "Listener");
    bind_cone<L::Cone>(listener);
    listener
        .def_property_static("global_volume", [](const py::object&) { return L::getGlobalVolume(); },
                             [](const py::object&, float volume) { L::setGlobalVolume(volume); })
        .def_property_static("position", [](const py::object&) { return L::getPosition(); },
                             [](const py::object&, const sf::Vector3f& position) { L::setPosition(position); })
        .def_property_static("direction", [](const py::object&) { return L::getDirection(); },
                             [](const py::object&, const sf::Vector3f& direction) { L::setDirection(direction); })
        .def_property_static("velocity", [](const py::object&) { return L::getVelocity(); },
                             [](const py::object&, const sf::Vector3f& velocity) { L::setVelocity(velocity); })
        .def_property_static("cone", [](const py::object&) { return L::getCone(); },
                             [](const py::object&, const L::Cone& cone) { L::setCone(cone); })
        .def_property_static("up_vector", [](const py::object&) { return L::getUpVector(); },
                             [](const py::object&, const sf::Vector3f& up) { L::setUpVector(up); });

    namespace P = sf::PlaybackDevice;
    py::class_<PlaybackDeviceTag>(sfml, "PlaybackDevice")
        .def_static("get_available_devices", &P::getAvailableDevices, nogil())
        .def_static("get_default_device", &P::getDefaultDevice, nogil())
        .def_static("set_device", &P::setDevice, "name"_a, nogil())
        .def_static("get_device", &P::getDevice, nogil());
}

void bind_sources(py::module_& sfml)
{
    /* SoundSource class */
    using Source = sf::SoundSource;
    py::class_<Source, Holder<Source>> source(sfml, "SoundSource", py::dynamic_attr());
    py::enum_<Source::Status>(source, "Status")
        .value("Stopped", Source::Status::Stopped)
        .value("Paused", Source::Status::Paused)
        .value("Playing", Source::Status::Playing)
        .export_values();
    bind_cone<Source::Cone>(source);
    property(source, "pitch", &Source::getPitch, &Source::setPitch);
    property(source, "pan", &Source::getPan, &Source::setPan);
    property(source, "volume", &Source::getVolume, &Source::setVolume);
    property(source, "spatialization_enabled", &Source::isSpatializationEnabled, &Source::setSpatializationEnabled);
    property(source, "position", &Source::getPosition, &Source::setPosition);
    property(source, "direction", &Source::getDirection, &Source::setDirection);
    property(source, "cone", &Source::getCone, &Source::setCone);
    property(source, "velocity", &Source::getVelocity, &Source::setVelocity);
    property(source, "doppler_factor", &Source::getDopplerFactor, &Source::setDopplerFactor);
    property(source, "directional_attenuation_factor", &Source::getDirectionalAttenuationFactor, &Source::setDirectionalAttenuationFactor);
    property(source, "relative_to_listener", &Source::isRelativeToListener, &Source::setRelativeToListener);
    property(source, "min_distance", &Source::getMinDistance, &Source::setMinDistance);
    property(source, "max_distance", &Source::getMaxDistance, &Source::setMaxDistance);
    property(source, "min_gain", &Source::getMinGain, &Source::setMinGain);
    property(source, "max_gain", &Source::getMaxGain, &Source::setMaxGain);
    property(source, "attenuation", &Source::getAttenuation, &Source::setAttenuation);
    property_readonly(source, "status", &Source::getStatus);
    source.def("play", [](Source& self) {
            StartedSounds::instance().add(&self);
            self.play();
        }, nogil())
        .def("pause", &Source::pause, nogil())
        .def("stop", &Source::stop, nogil())
        .def("set_effect_processor", [](Source& self, const py::object& function) {
            auto effect = to_effect(function);
            const py::gil_scoped_release release;
            self.setEffectProcessor(std::move(effect));
        }, "effect_processor"_a,
        "Process the sound with function(input, output, channel_count), where input and output are memoryviews of\n"
        "interleaved floats. It returns None, or a tuple with the number of frames read and written. None removes it.");

    /* Sound class */
    using Sound = sf::Sound;
    py::class_<Sound, Source, Holder<Sound>> sound(sfml, "Sound");
    sound.def(py::init<const sf::SoundBuffer&>(), "buffer"_a, py::keep_alive<1, 2>())
        .def_property("buffer", py::cpp_function(&Sound::getBuffer, py::return_value_policy::reference), [](const py::object& self, const py::object& buffer) {
            auto& cpp_self = self.cast<Sound&>();
            const auto& cpp_buffer = buffer.cast<const sf::SoundBuffer&>();
            {
                const py::gil_scoped_release release;
                cpp_self.setBuffer(cpp_buffer);
            }
            keep_reference(self, "_buffer", buffer);
        });
    property(sound, "looping", &Sound::isLooping, &Sound::setLooping);
    property(sound, "playing_offset", &Sound::getPlayingOffset, &Sound::setPlayingOffset);

    /* SoundStream class: can be subclassed in Python */
    using Stream = sf::SoundStream;
    py::class_<Stream, Source, PySoundStream, Holder<Stream>> stream(sfml, "SoundStream",
        "Base class of the streamed sounds. Subclasses call initialize(channel_count, sample_rate), and implement\n"
        "on_get_data(), which returns the next 16 bits samples or None at the end, and on_seek(time).\n"
        "They are called from another thread.");
    stream.def(py::init_alias<>())
        .def("initialize", [](Stream& self, unsigned int count, unsigned int rate, const std::optional<Channels>& channels) {
            auto* stream = dynamic_cast<PySoundStream*>(&self);
            if (!stream)
                throw py::type_error("only the subclasses of SoundStream made in Python can be initialized");
            const auto map = channel_map(count, channels);
            const py::gil_scoped_release release;
            stream->initialize(count, rate, map);
        }, "channel_count"_a, "sample_rate"_a, "channel_map"_a = py::none());
    property_readonly(stream, "channel_count", &Stream::getChannelCount);
    property_readonly(stream, "sample_rate", &Stream::getSampleRate);
    property_readonly(stream, "channel_map", &Stream::getChannelMap);
    property(stream, "looping", &Stream::isLooping, &Stream::setLooping);
    property(stream, "playing_offset", &Stream::getPlayingOffset, &Stream::setPlayingOffset);

    /* Music class. The file, the memory or the stream is read while the music plays */
    using Music = sf::Music;
    py::class_<Music, Stream, Holder<Music>> music(sfml, "Music");
    py::class_<Music::TimeSpan>(music, "TimeSpan")
        .def(py::init([](sf::Time offset, sf::Time length) { return Music::TimeSpan{offset, length}; }), "offset"_a = sf::Time(), "length"_a = sf::Time())
        .def_readwrite("offset", &Music::TimeSpan::offset)
        .def_readwrite("length", &Music::TimeSpan::length);
    music.def(py::init<>())
        .def(py::init([](const py::bytes& data) {
            const std::string_view view = data;
            return Holder<Music>(new Music(view.data(), view.size()));
        }), "data"_a, py::keep_alive<1, 2>())
        .def(py::init<const std::filesystem::path&>(), "filename"_a)
        .def(py::init<sf::InputStream&>(), "stream"_a, py::keep_alive<1, 2>())
        .def("open_from_file", &Music::openFromFile, "filename"_a, nogil())
        .def("open_from_memory", [](const py::object& self, const py::bytes& data) {
            auto& music = self.cast<Music&>();
            const std::string_view view = data;
            bool opened = false;
            {
                const py::gil_scoped_release release;
                opened = music.openFromMemory(view.data(), view.size());
            }
            keep_reference(self, "_source", data);
            return opened;
        }, "data"_a)
        .def("open_from_stream", [](const py::object& self, const py::object& stream) {
            auto& music = self.cast<Music&>();
            auto& cpp_stream = stream.cast<sf::InputStream&>();
            bool opened = false;
            {
                const py::gil_scoped_release release;
                opened = music.openFromStream(cpp_stream);
            }
            keep_reference(self, "_source", stream);
            return opened;
        }, "stream"_a);
    property_readonly(music, "duration", &Music::getDuration);
    property(music, "loop_points", &Music::getLoopPoints, &Music::setLoopPoints);
}

void bind_recorders(py::module_& sfml)
{
    /* SoundRecorder class: can be subclassed in Python */
    using Recorder = sf::SoundRecorder;
    py::class_<Recorder, PySoundRecorder, Holder<Recorder>> recorder(sfml, "SoundRecorder", py::dynamic_attr(),
        "Base class of the recorders. Subclasses implement on_process_samples(samples), which returns False to stop,\n"
        "and optionally on_start() and on_stop(). They are called from another thread.");
    recorder.def(py::init_alias<>())
        .def("start", [](Recorder& self, unsigned int rate) {
            StartedRecorders::instance().add(&self);
            return self.start(rate);
        }, "sample_rate"_a = 44100, nogil())
        .def("stop", &Recorder::stop, nogil())
        .def("set_device", &Recorder::setDevice, "name"_a, nogil())
        .def_static("get_available_devices", &Recorder::getAvailableDevices, nogil())
        .def_static("get_default_device", &Recorder::getDefaultDevice, nogil())
        .def_static("is_available", &Recorder::isAvailable, nogil());
    property_readonly(recorder, "sample_rate", &Recorder::getSampleRate);
    property_readonly(recorder, "device", [](const Recorder& self) { return std::string(self.getDevice()); });
    property(recorder, "channel_count", &Recorder::getChannelCount, &Recorder::setChannelCount);
    property_readonly(recorder, "channel_map", [](const Recorder& self) { return Channels(self.getChannelMap()); });

    /* SoundBufferRecorder class */
    py::class_<sf::SoundBufferRecorder, Recorder, Holder<sf::SoundBufferRecorder>>(sfml, "SoundBufferRecorder")
        .def(py::init<>())
        .def_property_readonly("buffer", &sf::SoundBufferRecorder::getBuffer, py::return_value_policy::reference_internal);
}
} // namespace

void bind_audio(py::module_& sfml)
{
    using C = sf::SoundChannel;
    py::enum_<C>(sfml, "SoundChannel")
        .value("Unspecified", C::Unspecified)
        .value("Mono", C::Mono)
        .value("FrontLeft", C::FrontLeft)
        .value("FrontRight", C::FrontRight)
        .value("FrontCenter", C::FrontCenter)
        .value("FrontLeftOfCenter", C::FrontLeftOfCenter)
        .value("FrontRightOfCenter", C::FrontRightOfCenter)
        .value("LowFrequencyEffects", C::LowFrequencyEffects)
        .value("BackLeft", C::BackLeft)
        .value("BackRight", C::BackRight)
        .value("BackCenter", C::BackCenter)
        .value("SideLeft", C::SideLeft)
        .value("SideRight", C::SideRight)
        .value("TopCenter", C::TopCenter)
        .value("TopFrontLeft", C::TopFrontLeft)
        .value("TopFrontRight", C::TopFrontRight)
        .value("TopFrontCenter", C::TopFrontCenter)
        .value("TopBackLeft", C::TopBackLeft)
        .value("TopBackRight", C::TopBackRight)
        .value("TopBackCenter", C::TopBackCenter);

    bind_files(sfml);
    bind_listener(sfml);
    bind_sources(sfml);
    bind_recorders(sfml);

    // The threads of SFML can't run Python code anymore once the interpreter exits
    py::module_::import("atexit").attr("register")(py::cpp_function([] {
        const py::gil_scoped_release release;
        StartedSounds::instance().stop_all();
        StartedRecorders::instance().stop_all();
    }));
}

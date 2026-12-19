#include "Input.h"
#include "StandardStream.h"
#include "Stdio.h"
#include "generated/Generated.h"
#if JAM_WINDOWS
#include <windows.h>
#endif
#if ! JAM_WINDOWS
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static bool isNullDevice (const std::filesystem::path& path)
{
    std::error_code deviceError;
    return std::filesystem::equivalent (path, std::filesystem::u8path (Id::nullDevice), deviceError);
}

#if JAM_WINDOWS
struct Input::Native
{
};
#else
struct Input::Native
{
#if defined (MAP_RESILIENT_MEDIA)
    static constexpr int mappingFlags { MAP_PRIVATE | MAP_RESILIENT_MEDIA };
#else
    static constexpr int mappingFlags { MAP_PRIVATE };
#endif

    explicit Native (size_t newSize)
        : address (::mmap (nullptr, newSize, PROT_READ, mappingFlags, STDIN_FILENO, 0)),
          size (newSize)
    {
    }

    ~Native()
    {
        if (address != MAP_FAILED)
            ::munmap (address, size);
    }

    void* address { MAP_FAILED };
    size_t size { 0 };

    JAM_DECLARE_NON_COPYABLE (Native)
};
#endif

static constexpr size_t maximumChunkSize { static_cast<size_t> (std::numeric_limits<int>::max()) };

static bool readChunkedInput (jam::FileInputStream& stream, jam::MemoryBlock& buffer, size_t size)
{
    buffer.setSize (size, false);
    auto* destination { static_cast<char*> (buffer.getData()) };
    size_t totalRead { 0 };

    while (totalRead < size)
    {
        const int chunkSize { static_cast<int> (std::min (size - totalRead, maximumChunkSize)) };
        const int numRead { stream.read (destination + totalRead, chunkSize) };

        if (numRead <= 0)
            return false;

        totalRead += static_cast<size_t> (numRead);
    }

    return true;
}

template <typename Function>
static bool readFifoInput (const jam::File& file, const Function& readAll)
{
    jam::FileInputStream stream { file };

    if (not stream.openedOk())
        return false;

    return readAll ([&stream] (char* destination, size_t maximumSize)
                    {
                        return stream.read (destination, static_cast<int> (std::min (maximumSize, maximumChunkSize)));
                    });
}

std::unique_ptr<Input> Input::fromFile (const jam::File& file, size_t maxReadSize)
{
    const auto path { std::filesystem::u8path (jam::Strings::getView (file.getFullPathName())) };
    std::error_code sizeError;
    const auto size { static_cast<size_t> (std::filesystem::file_size (path, sizeError)) };
    auto input { std::make_unique<Input> (Access {}) };

    if (sizeError.value() != 0)
    {
        if (isNullDevice (path))
            return input;

        std::error_code fifoError;
        const bool isFifo { maxReadSize != allBytes and std::filesystem::is_fifo (path, fifoError) };

        if (isFifo and readFifoInput (file, [&input] (const auto& readFn) { return input->setReadBytes (readFn, allLines); }))
            return input;

        return nullptr;
    }

    if (size > maxReadSize)
    {
        input->mappedFile = std::make_unique<jam::MemoryMappedFile> (file, jam::MemoryMappedFile::AccessMode::readOnly);

        if (input->mappedFile->getData() != nullptr)
        {
            input->bytes = { static_cast<const char*> (input->mappedFile->getData()), input->mappedFile->getSize() };
            return input;
        }
    }

    jam::FileInputStream stream { file };

    if (not stream.openedOk() or not readChunkedInput (stream, input->buffer, size))
        return nullptr;

    input->bytes = { static_cast<const char*> (input->buffer.getData()), size };
    return input;
}

Input::Input (Access) {}

Input::~Input() = default;

std::pair<jam::Result, std::unique_ptr<Input>> Input::create (const Source& source, int numLines)
{
    auto input { std::make_unique<Input> (Access {}) };

    if (std::holds_alternative<std::string_view> (source))
    {
        input->bytes = std::get<std::string_view> (source);
        return { jam::Result::ok(), std::move (input) };
    }

    if (not Stdio::isTerminalInput (source) and not hasData (source))
        return { jam::Result::ok(), std::move (input) };

    if (input->setMappedBytes() or input->setReadBytes (StandardStream::read, numLines))
        return { jam::Result::ok(), std::move (input) };

    return { jam::Result::fail (text::Diagnostics::failStandardInput), nullptr };
}

bool Input::isStream (const Source& source)
{
#if JAM_WINDOWS
    return std::holds_alternative<StandardInput> (source);
#else
    struct stat status {};
    return std::holds_alternative<StandardInput> (source) and (::fstat (STDIN_FILENO, &status) != 0 or not S_ISREG (status.st_mode));
#endif
}

bool Input::hasData (const Source& source)
{
    if (std::holds_alternative<std::string_view> (source))
        return true;

    if (std::holds_alternative<NullDevice> (source))
        return false;

#if JAM_WINDOWS
    const auto fileType { GetFileType (GetStdHandle (STD_INPUT_HANDLE)) };
    return fileType == FILE_TYPE_DISK or fileType == FILE_TYPE_PIPE;
#else
    struct stat status {};
    return ::fstat (STDIN_FILENO, &status) == 0 and (S_ISREG (status.st_mode) or S_ISFIFO (status.st_mode) or S_ISSOCK (status.st_mode));
#endif
}

std::string_view Input::getBytes() const noexcept
{
    return bytes;
}

bool Input::setMappedBytes()
{
#if JAM_WINDOWS
    return false;
#else
    struct stat status {};

    if (::fstat (STDIN_FILENO, &status) != 0 or not S_ISREG (status.st_mode))
        return false;

    const off_t offset { ::lseek (STDIN_FILENO, 0, SEEK_CUR) };

    if (offset < 0 or offset >= status.st_size)
        return offset >= 0;

    const size_t size { static_cast<size_t> (status.st_size) };
    auto mapping { std::make_unique<Native> (size) };

    if (mapping->address == MAP_FAILED)
        return false;

    native = std::move (mapping);
    bytes = std::string_view { static_cast<const char*> (native->address), size }.substr (static_cast<size_t> (offset));
    return ::lseek (STDIN_FILENO, status.st_size, SEEK_SET) == status.st_size;
#endif
}

bool Input::setReadBytes (const std::function<int64_t (char*, size_t)>& read, int numLines)
{
    static constexpr size_t initialCapacity { 64 * 1024 };
    size_t capacity { initialCapacity };
    size_t size { 0 };
    int lineCount { 0 };
    buffer.setSize (capacity, false);

    while (true)
    {
        if (size == capacity)
        {
            capacity *= 2;
            buffer.setSize (capacity, false);
        }

        auto* data { static_cast<char*> (buffer.getData()) };
        const auto numRead { read (data + size, capacity - size) };

        if (numRead == 0)
        {
            bytes = std::string_view { data, size };
            return true;
        }

        if (numRead < 0)
            return false;

        lineCount += static_cast<int> (jam::simd::countByte (data + size, static_cast<size_t> (numRead), static_cast<char> (Chars::newline)));
        size += static_cast<size_t> (numRead);

        if (lineCount >= numLines)
        {
            bytes = std::string_view { data, size };
            return true;
        }
    }
}

#ifndef HEATTREATFURNACE_STORAGE_IFILE_STORE_HPP
#define HEATTREATFURNACE_STORAGE_IFILE_STORE_HPP

#include <etl/string.h>
#include <etl/string_view.h>
#include <etl/vector.h>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace HeatTreatFurnace::Storage
{
    inline constexpr std::size_t MAX_FILE_NAME = 96U;
    inline constexpr std::size_t MAX_FILES = 64U;

    enum class Folder : std::uint8_t
    {
        Programs,
        Logs,
        State ///< Preferences, saved faults, the interrupted run, and history
    };

    struct FileInfo
    {
        etl::string<MAX_FILE_NAME> name;
        std::uint32_t size = 0U;
    };

    using FileList = etl::vector<FileInfo, MAX_FILES>;

    struct Space
    {
        std::uint64_t total = 0U;
        std::uint64_t free = 0U;
    };

    /**
     * @brief The only thing the library needs from a file system
     *
     * Implemented with LittleFS on the ESP32, ordinary files in the simulator, and memory in tests. Callers check names
     * that come from the network before using them here. Don't call it from the control task: writes can take a while.
     */
    class IFileStore
    {
    public:
        virtual ~IFileStore() = default;
        IFileStore(const IFileStore&) = delete;
        IFileStore& operator=(const IFileStore&) = delete;
        IFileStore(IFileStore&&) = delete;
        IFileStore& operator=(IFileStore&&) = delete;

        /// Size in bytes, or no value if there is no such file
        [[nodiscard]] virtual std::optional<std::uint32_t> GetSize(Folder aFolder, etl::string_view aName) = 0;

        /// Read from an offset, as much as fits. Returns false if the file can't be read
        [[nodiscard]] virtual bool Read(Folder aFolder, etl::string_view aName, std::uint32_t anOffset, etl::istring& aText) = 0;

        /// Create or replace a file. Must leave either the old or the new one if the power fails part way through
        [[nodiscard]] virtual bool Write(Folder aFolder, etl::string_view aName, etl::string_view aText) = 0;

        /// Add to the end of a file, creating it if needed
        [[nodiscard]] virtual bool Append(Folder aFolder, etl::string_view aName, etl::string_view aText) = 0;

        /// Returns false if there is no such file, or it can't be deleted
        virtual bool Remove(Folder aFolder, etl::string_view aName) = 0;

        /// Files sorted by name. Any past MAX_FILES are left out
        virtual void List(Folder aFolder, FileList& aList) = 0;

        [[nodiscard]] virtual Space GetSpace() = 0;

    protected:
        IFileStore() = default;
    };

    /// Read a whole file. Returns false if it's missing, or too large for the text
    [[nodiscard]] bool ReadAll(IFileStore& aStore, Folder aFolder, const etl::string_view& aName, etl::istring& aText);
}

#endif // HEATTREATFURNACE_STORAGE_IFILE_STORE_HPP

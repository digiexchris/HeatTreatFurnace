#include "Communication/IWebAssetProvider.hpp"
#include <etl/array.h>

namespace HeatTreatFurnace::Communication
{
    namespace
    {
        struct FileType
        {
            etl::string_view extension;
            etl::string_view mimeType;
        };

        constexpr etl::array<FileType, 15U> FILE_TYPES{{
            {".html", "text/html; charset=utf-8"},
            {".htm", "text/html; charset=utf-8"},
            {".js", "application/javascript; charset=utf-8"},
            {".css", "text/css; charset=utf-8"},
            {".json", "application/json; charset=utf-8"},
            {".png", "image/png"},
            {".jpg", "image/jpeg"},
            {".jpeg", "image/jpeg"},
            {".gif", "image/gif"},
            {".svg", "image/svg+xml"},
            {".ico", "image/x-icon"},
            {".map", "application/json"},
            {".woff", "font/woff"},
            {".woff2", "font/woff2"},
            {".ttf", "font/ttf"}
        }};
    }

    etl::string_view GetMimeType(const etl::string_view& aPath)
    {
        etl::string_view mimeType = "application/octet-stream";
        for (const FileType& type : FILE_TYPES)
        {
            if (aPath.ends_with(type.extension))
            {
                mimeType = type.mimeType;
            }
        }
        return mimeType;
    }
}

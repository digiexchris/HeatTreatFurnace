#ifndef HEATTREATFURNACE_COMMUNICATION_IWEB_ASSET_PROVIDER_HPP
#define HEATTREATFURNACE_COMMUNICATION_IWEB_ASSET_PROVIDER_HPP

#include <cstdint>
#include <etl/optional.h>
#include <etl/span.h>
#include <etl/string_view.h>

namespace HeatTreatFurnace::Communication
{
    /**
     * @brief Represents a web asset (file) to be served
     */
    struct WebAsset
    {
        etl::span<const std::uint8_t> content;
        etl::string_view mimeType; ///< For the Content-Type header
    };

    /**
     * @brief Abstract interface for providing web assets (HTML, JS, CSS, images)
     *
     * Implementations:
     * - FilesystemAssetProvider: Reads from filesystem (simulator)
     * - SPIFFSAssetProvider: Reads from SPIFFS partition (ESP32, future)
     */
    class IWebAssetProvider
    {
    public:
        virtual ~IWebAssetProvider() = default;
        IWebAssetProvider(const IWebAssetProvider&) = delete;
        IWebAssetProvider& operator=(const IWebAssetProvider&) = delete;
        IWebAssetProvider(IWebAssetProvider&&) = delete;
        IWebAssetProvider& operator=(IWebAssetProvider&&) = delete;

        /**
         * @brief Get asset by URL path
         * @param aPath URL path (e.g., "/index.html", "/app.js", "/icons/heat.png")
         * @return The asset, or nothing if there's no such file
         *
         * The path "/" should typically map to "/index.html".
         * Implementations should prevent directory traversal attacks.
         */
        virtual etl::optional<WebAsset> GetAsset(etl::string_view aPath) = 0;

        /**
         * @brief Release asset data if it was dynamically allocated
         * @param aAsset Asset to release
         *
         * Call this after sending the asset to free any allocated memory.
         * Safe to call on assets that don't need releasing.
         */
        virtual void ReleaseAsset(WebAsset& aAsset) = 0;

    protected:
        IWebAssetProvider() = default;
    };

    /// The Content-Type for a file name or path, from its extension
    [[nodiscard]] etl::string_view GetMimeType(const etl::string_view& aPath);
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_IWEB_ASSET_PROVIDER_HPP

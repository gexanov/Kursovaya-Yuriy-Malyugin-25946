/** @file booking_file.hpp
 *  @brief File-backed storage for the cinema catalog and its active bookings.
 */
#pragma once

#include "cinema.hpp"

#include <filesystem>

namespace cinema {

/// Stores a complete snapshot in a local text file for a single writer.
class BookingFile final : public BookingStore {
public:
    /// Use the given file path for loading and saving.
    explicit BookingFile(std::filesystem::path path);
    /**
     * @brief Read CINEMA3 or convert a CINEMA1 or CINEMA2 snapshot in memory.
     * @return Stored records, or demoData() when the file does not exist.
     * @throws std::runtime_error The file cannot be read or its structure is invalid.
     */
    BookingData load() const override;
    /**
     * @brief Write a CINEMA3 snapshot to a sibling temporary file and rename it into place.
     * @param data Snapshot to serialize.
     * @throws std::runtime_error Writing or replacing the destination fails.
     */
    void save(const BookingData& data) const override;

private:
    std::filesystem::path path_;
};

} // namespace cinema

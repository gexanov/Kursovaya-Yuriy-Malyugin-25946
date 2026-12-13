#include "app.hpp"
#include "booking_file.hpp"
#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <filesystem>
#include <stdexcept>

namespace {

int runCinema(const cinema::BookingStore& store, bool demo) {
    cinema::Cinema model(store);
    App window(model);
    if (demo) {
        window.setWindowTitle("Кинотеатр — демонстрация без записи на диск");
    }
    window.show();
    return QApplication::exec();
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    application.setApplicationName("CinemaSeatBooking");
    application.setApplicationDisplayName("Кинотеатр");
    try {
        if (application.arguments().contains("--demo")) {
            cinema::MemoryStore store;
            return runCinema(store, true);
        }

        const QString path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (path.isEmpty() || !QDir().mkpath(path))
            throw std::runtime_error("Не удалось открыть папку кинотеатра");
        QDir directory(path);
        QLockFile lock(directory.filePath("bookings.lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock()) {
            QMessageBox::warning(nullptr, "Кинотеатр", lock.error() == QLockFile::LockFailedError
                ? "Окно бронирования уже открыто." : "Не удалось заблокировать файл данных.");
            return 1;
        }
        const QString fileName = directory.filePath("bookings.txt");
        cinema::BookingFile store(std::filesystem::u8path(fileName.toUtf8().toStdString()));
        return runCinema(store, false);
    } catch (const std::exception& error) {
        QMessageBox::critical(nullptr, "Кинотеатр", QString::fromUtf8(error.what()));
        return 1;
    }
}

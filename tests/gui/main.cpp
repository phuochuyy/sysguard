#include <gtest/gtest.h>

#include <QApplication>

// GoogleTest with a QApplication, so that tests can create widgets and run the
// event loop. Uses the offscreen platform unless another one is forced.
int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QApplication app(argc, argv);
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

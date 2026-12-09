from platformio.test.runners.googletest import GoogletestTestRunner


class CustomTestRunner(GoogletestTestRunner):
    # GoogleTest 1.17 requires C++17; bundled Windows GCC is older.
    EXTRA_LIB_DEPS = ['google/googletest@1.12.1']

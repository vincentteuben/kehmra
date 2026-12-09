from platformio.test.runners.googletest import GoogletestTestRunner


class CustomTestRunner(GoogletestTestRunner):
    # GoogleTest 1.17 requires C++17; bundled Windows GCC is older.
    EXTRA_LIB_DEPS = ['google/googletest@1.12.1']

    def on_testing_line_output(self, line):
        # Show benchmark output even without -v; let the normal parser handle tests.
        if not self.options.verbose:
            stripped = line.strip()
            if stripped.startswith("RGBA8888 - 64x64 - calls") or (
                stripped.endswith("x") and stripped[:-1].split()
                and stripped[:-1].split()[-1].isdigit()
            ):
                import click
                click.echo(line, nl=False)
        super().on_testing_line_output(line)

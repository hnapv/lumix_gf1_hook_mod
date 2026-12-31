.PHONY: test clean
CC ?= cc

test:
	mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -pedantic -Isrc/exposure src/exposure/ap_controller.c tests/test_controller.c -o build/test_controller
	./build/test_controller
	$(CC) -std=c99 -Wall -Wextra -Werror -pedantic -Isrc/exposure src/exposure/gf1_preview_probe.c tests/test_probe.c -o build/test_probe
	./build/test_probe
	$(CC) -std=c99 -Wall -Wextra -Werror -pedantic -Isrc/exposure src/exposure/gf1_preview_probe.c src/exposure/gf1_diag_text.c src/exposure/gf1_diag_target.c tests/test_diag.c -o build/test_diag
	./build/test_diag
	$(CC) -std=c99 -Wall -Wextra -Werror -pedantic -Isrc/exposure tests/test_menu_diag.c -o build/test_menu_diag
	./build/test_menu_diag
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -pedantic -Isrc/smooth src/smooth/smooth_exposure.c tests/test_smooth.c -lm -o build/test_smooth
	./build/test_smooth
	python3 -m unittest discover -s tests -p 'test_*.py' -v

clean:
	rm -rf build tests/__pycache__ tools/__pycache__

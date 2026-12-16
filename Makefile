# Makefile del simulador de kernel (C++17, pthreads).
#
# Uso: make [target] [CXX=clang++] [GUI=1]
# Cada variante compila en su propio directorio: build/<variante>/ (o build/<variante>-gui/ con GUI=1)
#   release (por defecto) -O2 | debug -g -O0 | tsan ThreadSanitizer | asan Address+UBSan
# Los targets de variante se relanzan a si mismos con VARIANT=<v>.

SHELL := /bin/bash
CXX ?= g++
BASE_FLAGS := -std=c++17 -Wall -Wextra -pthread -I. -Iinclude

GUI ?= 0
VARIANT ?= release
ifeq ($(VARIANT),release)
  VFLAGS := -O2
else ifeq ($(VARIANT),debug)
  VFLAGS := -g -O0
else ifeq ($(VARIANT),tsan)
  VFLAGS := -g -O1 -fsanitize=thread
else ifeq ($(VARIANT),asan)
  VFLAGS := -g -O1 -fsanitize=address,undefined
else
  $(error VARIANT desconocida: $(VARIANT))
endif

CXXFLAGS += $(BASE_FLAGS) $(VFLAGS)
LDFLAGS  += $(VFLAGS)

ifeq ($(GUI),1)
  BUILD       := build/$(VARIANT)-gui
  IMGUI_DIR   := third_party/imgui
  IMGUI_SRCS  := $(IMGUI_DIR)/imgui.cpp \
                 $(IMGUI_DIR)/imgui_draw.cpp \
                 $(IMGUI_DIR)/imgui_tables.cpp \
                 $(IMGUI_DIR)/imgui_widgets.cpp \
                 $(IMGUI_DIR)/backends/imgui_impl_glfw.cpp \
                 $(IMGUI_DIR)/backends/imgui_impl_opengl3.cpp
  IMGUI_OBJS  := $(IMGUI_SRCS:%.cpp=$(BUILD)/%.o)
  CXXFLAGS    += -DHABILITAR_GUI -I$(IMGUI_DIR) -I$(IMGUI_DIR)/backends
  LDLIBS      += -lglfw -lGL -ldl
else
  BUILD       := build/$(VARIANT)
  IMGUI_OBJS  :=
endif

SRCS      := $(wildcard src/*.cpp)
OBJS      := $(SRCS:src/%.cpp=$(BUILD)/%.o)
LIB_OBJS  := $(filter-out $(BUILD)/main.o,$(OBJS)) $(IMGUI_OBJS)
TESTS     := $(sort $(wildcard tests/test_*.cpp))
TEST_BINS := $(TESTS:tests/%.cpp=$(BUILD)/tests/%)

.PHONY: all release debug tsan asan test test-tsan run clean help \
        _bin _tests-run

all: release ## Compila la variante release (por defecto)

release: ## Compila build/release/simulador (-O2; usar GUI=1 para interfaz grafica)
	@$(MAKE) --no-print-directory VARIANT=release GUI=$(GUI) _bin
debug: ## Compila build/debug/simulador (-g -O0)
	@$(MAKE) --no-print-directory VARIANT=debug GUI=$(GUI) _bin
tsan: ## Compila build/tsan/simulador con ThreadSanitizer
	@$(MAKE) --no-print-directory VARIANT=tsan GUI=$(GUI) _bin
asan: ## Compila build/asan/simulador con Address+UndefinedBehaviorSanitizer
	@$(MAKE) --no-print-directory VARIANT=asan GUI=$(GUI) _bin
test: ## Compila y ejecuta todas las pruebas (release)
	@$(MAKE) --no-print-directory VARIANT=release GUI=$(GUI) _tests-run
test-tsan: ## Igual que test, pero con ThreadSanitizer
	@$(MAKE) --no-print-directory VARIANT=tsan GUI=$(GUI) _tests-run
run: release ## Ejecuta build/release/simulador (o -gui si GUI=1)
	@$(BUILD)/simulador
clean: ## Borra build/
	rm -rf build
help: ## Muestra esta ayuda
	@grep -hE '^[a-z-]+:.*## ' $(MAKEFILE_LIST) | sed -E 's/^([a-z-]+):.*## (.*)/  \1\t\2/'

# --- Reglas internas (se ejecutan con VARIANT definido) ---
_bin: $(BUILD)/simulador

$(BUILD)/simulador: $(OBJS) $(IMGUI_OBJS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/third_party/imgui/%.o: third_party/imgui/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -w -MMD -MP -c $< -o $@

$(BUILD)/tests/%: tests/%.cpp $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -MF $@.d $< $(LIB_OBJS) $(LDFLAGS) $(LDLIBS) -o $@

# Ejecuta todas las pruebas sin detenerse en el primer fallo.
_tests-run: $(TEST_BINS)
	@ok=0; fallo=0; \
	for t in $(TEST_BINS); do \
	  n=$$(basename $$t); \
	  if timeout 120 $$t < /dev/null; then echo "OK $$n"; ok=$$((ok+1)); \
	  else echo "FALLO $$n"; fallo=$$((fallo+1)); fi; \
	done; \
	if [ -f tests/prueba_consola.sh ]; then \
	  if timeout 120 bash tests/prueba_consola.sh < /dev/null; then echo "OK prueba_consola.sh"; ok=$$((ok+1)); \
	  else echo "FALLO prueba_consola.sh"; fallo=$$((fallo+1)); fi; \
	fi; \
	echo "$$ok pruebas OK, $$fallo fallidas"; \
	[ $$fallo -eq 0 ]

-include $(OBJS:.o=.d) $(TEST_BINS:=.d)

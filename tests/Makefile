CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined
SRC = test_core.cpp ../components/gravity980/protocol.cpp ../components/cook_assistant/predictor.cpp \
      ../components/cook_assistant/history.cpp ../components/cook_assistant/program.cpp \
      ../components/cook_assistant/fuel.cpp ../components/standalone/pin_auth.cpp ../components/peer/peer_core.cpp

test_core: $(SRC) $(wildcard ../components/*/*.h)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

test_display: test_display.cpp ../firmware/display/smoker_display.h
	$(CXX) $(CXXFLAGS) -o $@ test_display.cpp

test_status_light: test_status_light.cpp ../firmware/status_light.h
	$(CXX) $(CXXFLAGS) -o $@ test_status_light.cpp

run: test_core test_display test_status_light
	./test_core
	./test_display
	./test_status_light

.PHONY: run
.DEFAULT_GOAL := run

CXXFLAGS = -std=c++17
all: demo

demo: main.o wide.o
	$(CXX) $(CXXFLAGS) $^ -o $@

%.o: %.cpp wide.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

CXXFLAGS = -std=c++17
all: demo

demo: main.o wide.o
	$(CXX) $(CXXFLAGS) $^ -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include main.d wide.d

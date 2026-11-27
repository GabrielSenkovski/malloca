CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -g

malloca: main.cpp disco.cpp lista_livre.cpp comandos.cpp malloca.hpp
	$(CXX) $(CXXFLAGS) main.cpp disco.cpp lista_livre.cpp comandos.cpp -o malloca

teste: malloca
	./teste.sh

clean:
	rm -f malloca
#include "../Plugin/src/CurveNumbers.h"
#include <iostream>
#include <string_view>
#include <random>

int main() {
    using namespace fusion::curve_numbers;
    auto exact = [](double x) {
        const auto text = decimal(x);
        double y = 0;
        return number(text.data(),text.data()+text.size(),y) &&
               x == y && std::signbit(x) == std::signbit(y);
    };
    for (double x : {-0.,0.,1.,-1.,1.e-64,-2.e-50,std::nextafter(.25,0.),std::nextafter(.25,1.)})
        if (!exact(x)) return 1;
    std::mt19937_64 rnd(2026);
    for (int i=0;i<10000;++i) {
        double x = std::generate_canonical<double,53>(rnd);
        if (!exact(x) || !exact(2*x-1)) return 2;
    }
    for (std::string_view s : {"","+1","1,5"," 1","1 ","6e","3x","inf","NaN","1e999"}) {
        double x=0;
        if (number(s.data(),s.data()+s.size(),x)) return 3;
    }
    std::cout << "20,008 exact decimal round trips including tiny bends and adjacent positions\n";
}

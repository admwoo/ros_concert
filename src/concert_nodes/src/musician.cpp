#include <chrono>
#include <memory>

#include "rclcpp/rclcpp.hpp"

using namespace std::chrono_literals;

class Musician : public rclcpp::Node {
    public: 

    private:


}

int main(int argc, char* argv) {
    rclcpp::init(argc, argv);
    rclcpp::spin(std::SharedPtr<Musician>());
    rclcpp::shutdown();
}
#include <chrono>
#include <memory>
#include <algorithm>
#include <thread>
#include <iostream>
#include <sstream>

#include "rclcpp/rclcpp.hpp"
#include "interfaces/msg/concert_info.hpp"
#include "interfaces/srv/buy_ticket.hpp"


class Customer : public rclcpp::Node {
    public:
        Customer(const uint32_t& customer_id) : 
            Node("customer_node"), customer_id_(customer_id) {
            RCLCPP_INFO_STREAM(this->get_logger(), "Customer " << customer_id_ << " node started");

            auto topic_callback = [this] (const interfaces::msg::ConcertInfo& msg) {
                RCLCPP_INFO_STREAM(this->get_logger(), "Received info for " << msg.concert_count << " concerts.");
                for (uint32_t i = 0; i < msg.concert_count; ++i) {
                    std::cout << "===================================" << std::endl;
                    std::cout << "Concert ID: "<< i << std::endl;
                    std::cout << "Concert Name: "<< msg.concert_names[i] << std::endl;
                    std::cout << "Musician Name: "<< msg.musn_names[i] << std::endl;
                    std::cout << "Concert Date: "<< msg.concert_dates[i] << std::endl;
                    std::cout << "Ticket Price: "<< msg.prices[i] << std::endl;
                    std::cout << "Remaining Days: "<< msg.remng_durations[i] << std::endl;
                    std::cout << "===================================" << std::endl;

                }
            };

            subscriber_ = 
                this->create_subscription<interfaces::msg::ConcertInfo>("concert_info", 10, topic_callback);
            client_ = this->create_client<interfaces::srv::BuyTicket>("buy_ticket");
        }

        void buy_tickets(uint32_t concert_id, uint32_t quantity) {
            RCLCPP_INFO(this->get_logger(), "Buying tickets");
            
            // Check if service is available
            if (!client_->wait_for_service(std::chrono::seconds(2))) {
                RCLCPP_ERROR(this->get_logger(), "Service not available");
                return;
            }

            auto request = std::make_shared<interfaces::srv::BuyTicket::Request>();
            request->id = 0;
            request->customer_id = this->customer_id_;
            request->concert_id = concert_id;
            request->quantity = quantity;
            request->price = 0;

            auto result = client_->async_send_request(request);
            auto status = result.wait_for(std::chrono::seconds(5));
    
            if (status == std::future_status::ready) {
                auto response = result.get();

                if (response->success) {
                    RCLCPP_INFO(this->get_logger(), response->message.c_str());
                }
                else {
                    RCLCPP_ERROR(this->get_logger(), response->message.c_str());
                } 
            } 
            else {
                RCLCPP_ERROR(this->get_logger(), "Service call fail");
            }
        }
        
    private:
        rclcpp::Subscription<interfaces::msg::ConcertInfo>::SharedPtr subscriber_;
        rclcpp::Client<interfaces::srv::BuyTicket>::SharedPtr client_;
        
        uint32_t customer_id_;

};

int main(int argc, char* argv[]) {

    if (argc < 2) {
        std::cerr << "Usage: ros2 run concert_nodes customer_node <customer_id>" << std::endl;
    }


    uint32_t customer_id = std::stoul(argv[1]);
    rclcpp::init(argc, argv);

    auto customer_node = std::make_shared<Customer>(customer_id);

    std::thread spin_thread([customer_node]() {
        rclcpp::spin(customer_node);
    });

    // Interactive command loop
    std::cout << "\nCommands:\n";
    std::cout << "  buy <concert_id> <quantity>\n";
    std::cout << "  quit\n\n";

    std::string line;
    while (rclcpp::ok() && std::getline(std::cin, line)) {
        if (line == "quit") {
            break;
        }

        std::istringstream iss(line);
        std::string command;
        iss >> command;

        if (command == "buy") {
            uint32_t concert_id, quantity;
            iss >> concert_id >> quantity;

            if (iss && quantity > 0) {
                customer_node->buy_tickets(concert_id, quantity);
            }
            else {
                std::cout << "usage: buy <concert_id> <quantity> \n";
            }
        }
        else {
            std::cout << "Unknown command\n";
        }
    }

    rclcpp::shutdown();
    spin_thread.join();

    return 0;
}
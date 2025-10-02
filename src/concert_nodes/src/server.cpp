#include <chrono>
#include <memory>
#include <functional>
#include <thread>

#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include "interfaces/msg/concert_info.hpp"
#include "interfaces/srv/buy_ticket.hpp"
#include "interfaces/action/ticket_sale.hpp"

using namespace std::chrono_literals;

class ConcertServer : public rclcpp::Node {

    public:
        using TicketSale = interfaces::action::TicketSale;
        using GoalHandleTicketSale = rclcpp_action::ServerGoalHandle<TicketSale>;

        ConcertServer(const rclcpp::NodeOptions& options = rclcpp::NodeOptions()) 
        : Node("concert_server", options) {
            publisher_ = 
                this->create_publisher<interfaces::msg::ConcertInfo>("concert_info", 10);
            buy_service_ = 
                this->create_service<interfaces::srv::BuyTicket>(
                    "buy_ticket", 
                    [this](const std::shared_ptr<interfaces::srv::BuyTicket::Request> request,
                           std::shared_ptr<interfaces::srv::BuyTicket::Response> response) {
                        this->ticket_purchase(request, response);
                    });
            
            auto handle_goal = [this](
                const rclcpp_action::GoalUUID& uuid,
                std::shared_ptr<const TicketSale::Goal> goal) {

                RCLCPP_INFO(this->get_logger(), "Received goal request with order id %d", goal->id);
                (void)uuid;
                return rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
            };

            auto handle_cancel = [this](
                const std::shared_ptr<GoalHandleTicketSale> goal_handle) {
                
                RCLCPP_INFO(this->get_logger(), "Received request to cancel goal");
                (void)goal_handle;
                return rclcpp_action::CancelResponse::ACCEPT;
            };

            auto handle_accept = [this](
                const std::shared_ptr<GoalHandleTicketSale> goal_handle) {

                auto execute_in_thread = [this, goal_handle](){return this->execute(goal_handle);};
                std::thread{execute_in_thread}.detach();
            };
            
            
            this->action_server_ = rclcpp_action::create_server<TicketSale>(
                this,
                "ticket_sale",
                handle_goal,
                handle_cancel,
                handle_accept
            );

            // Create callback to publish messages periodically
            auto publish_msg = [this]() -> void {
                // Creates a ConcertInfo message instance to publish
                auto message = interfaces::msg::ConcertInfo();
                message.concert_count = concert_count_;
                message.concert_names = concert_names_;
                message.musn_names = musn_names_;
                message.concert_dates = concert_dates_;
                message.prices = prices_;
                message.remng_durations = remng_durations_;
                RCLCPP_INFO(this->get_logger(), "Publishing info for %u concerts.", message.concert_count);

                this->publisher_->publish(message);
            };
            timer_ = this->create_wall_timer(10s, publish_msg);
        }
    private:
        void ticket_purchase(const std::shared_ptr<interfaces::srv::BuyTicket::Request> request,
                            std::shared_ptr<interfaces::srv::BuyTicket::Response> response) {
            RCLCPP_INFO(this->get_logger(), "Received request to buy %u tickets for concert id %u", request->quantity, request->concert_id);
            if (request->concert_id >= concert_count_) {
                response->message = "Purchase Unsuccessful: invalid concert id";
                response->success = false;
                return;
            }
            uint32_t purchase_total = request->quantity * prices_[request->concert_id];

            
            std::lock_guard<std::mutex> lock(sales_mutex_);
            for (auto& sale : active_sales_) {
                if (sale.concert_id == request->concert_id) {
                    sale.tickets_sold += request->quantity;
                    sale.total_revenue += purchase_total;
                    break;
                }
            }

            response->message = "Successfully purchased " + std::to_string(request->quantity) + 
                                " tickets for " + concert_names_[request->concert_id] + " for $" + std::to_string(purchase_total);
            response->success = true;
        }

        void execute(const std::shared_ptr<GoalHandleTicketSale> goal_handle) {
            RCLCPP_INFO(this->get_logger(), "Executing goal for concert: %s",
                        goal_handle->get_goal()->concert_name.c_str());
            // Checks every 1 second
            rclcpp::Rate loop_rate(1);
            
            const auto goal = goal_handle->get_goal();
            auto feedback = std::make_shared<TicketSale::Feedback>();
            //auto& sequence = feedback->partial_sequence;
            auto result = std::make_shared<TicketSale::Result>();
            
            // Update data store of concert info
            concert_count_++;
            concert_names_.push_back(goal->concert_name);
            musn_names_.push_back(goal->musn_name);
            concert_dates_.push_back(goal->concert_date);
            prices_.push_back(goal->price);
            remng_durations_.push_back(goal->duration);


            ActiveSale sale;
            sale.concert_id = concert_id;
            sale.goal_handle = goal_handle;
            sale.tickets_sold = 0;
            sale.total_revenue = 0;
            
            {
                std::lock_guard<std::mutex> lock(sales_mutex_);
                active_sales_.push_back(sale);
            }

            RCLCPP_INFO(this->get_logger(), "Concert %u posted: %s by %s, %u tickets at $%u each",
                concert_id, goal->concert_name.c_str(), goal->musn_name.c_str(),
                goal->quantity, goal->price);

            uint32_t remaining_duration = goal->duration;

            while (remaining_duration > 0 && tickets_sold < goal->quantity) {
                if (goal_handle->is_canceling()) {
                    std::lock_guard<std::mutex> lock(sales_mutex_);
                    auto it = std::find_if
                    result->sale_count = tickets_sold;
                    result->revenue = total_revenue;
                    goal_handle->canceled(result);
                    RCLCPP_INFO(this->get_logger(), "Goal canceled");
                    return;
                }



                feedback->sale_count = tickets_sold;
                feedback->revenue = total_revenue;
                feedback->remng_duration = remaining_duration;
                goal_handle->publish_feedback(feedback);

                --remaining_duration;
                loop_rate.sleep();
            }

            if (rclcpp::ok()) {
                result->sale_count = tickets_sold;
                result->revenue = total_revenue;
                goal_handle->succeed(result);
                RCLCPP_INFO(this->get_logger(), "Goal succeeded, sold %u tickets for $%u",
                            tickets_sold, total_revenue);
            }



            return;
        }

        struct ActiveSale { 
            uint32_t concert_id;
            std::shared_ptr<GoalHandleTicketSale> goal_handle;
            uint32_t tickets_sold;
            uint32_t total_revenue;
        };
        
        rclcpp::Publisher<interfaces::msg::ConcertInfo>::SharedPtr publisher_;
        rclcpp::Service<interfaces::srv::BuyTicket>::SharedPtr buy_service_;
        rclcpp_action::Server<interfaces::action::TicketSale>::SharedPtr action_server_;
        rclcpp::TimerBase::SharedPtr timer_;

        uint32_t concert_count_ = 3;
        std::vector<std::string> concert_names_ = {"Lollapalooza", "Coachella", "The Big House"};
        std::vector<std::string> musn_names_ = {"Various Artists", "Various Artists", "Zach Bryan"};
        std::vector<std::string> concert_dates_ = {"2026-7-31", "2026-4-10", "2025-9-27"};
        std::vector<uint32_t> prices_ = {415, 649, 170};
        std::vector<uint32_t> remng_durations_ = {307, 195, 0};

        std::vector<ActiveSale> active_sales_;
        std::mutex sales_mutex_;
};

int main(int argc, char* argv[]) {
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<ConcertServer>());
    rclcpp::shutdown();
}
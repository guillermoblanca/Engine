#pragma once
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// What somebody did, as something that can be sent: the name of what they did and what they did it with ("buyBot", "porter"). Every action of a
// player on the rules (Game's public functions that change it) says its order through Game::OnOrder as it begins, and Orders::Do does it again
// on another copy of the same game: how a shared game is played (Coop.h). What the rules do on their own (Tick) says nothing: it goes on by
// itself in every copy. An order that comes from outside is not trusted: what does not fit (an index, a roll that is no number) does nothing.
//
// A new action of the player: one line at its beginning (`const Ordered said(*this, "name", { its arguments });`) and one in the table of
// Orders.cpp. The test incremental_coop does every one of the table on two copies and compares them.
namespace GB::Incremental
{
	class Game;

	struct OrderArg
	{
		OrderArg() = default;
		OrderArg(const std::string& s) : Text(s), IsText(true) {}
		OrderArg(const char* s) : Text(s), IsText(true) {}
		template<class T, class = std::enable_if_t<std::is_arithmetic_v<T>>> OrderArg(T n) : Number(static_cast<double>(n)) {}
		std::string Text;
		double Number = 0.0;
		bool IsText = false;
		bool operator==(const OrderArg&) const = default;
	};

	struct Order
	{
		int Player = 0;
		std::string What;
		std::vector<OrderArg> With;
		bool operator==(const Order&) const = default;
		int Int(size_t i) const;                  // -1: none, or no whole number
		float Float(size_t i, float low, float high, float otherwise = 0.0f) const;
		std::string Word(size_t i) const { return i < With.size() && With[i].IsText ? With[i].Text : std::string(); }
	};

	namespace Orders
	{
		// Done by order.Player. False: there is no such order, or it does not fit (nothing was done). It says nothing to OnOrder.
		bool Do(Game& game, const Order& order);
		std::vector<std::string> All();           // their names
		std::string ToText(const Order& order);   // JSON: ["name", ...]; the player goes apart
		bool FromText(std::string_view text, Order& order);   // false: it is not one
	}

	// Says an order as an action begins; what the action calls says nothing.
	class Ordered
	{
	public:
		Ordered(Game& game, const char* what, std::initializer_list<OrderArg> with);
		explicit Ordered(Game& game);             // quiet: nothing in here is an order
		~Ordered();
		Ordered(const Ordered&) = delete;
		Ordered& operator=(const Ordered&) = delete;
	private:
		Game& m_Game;
	};
}

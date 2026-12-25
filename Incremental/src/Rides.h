#pragma once
#include <glm/glm.hpp>
#include <functional>
#include <map>
#include <string>
#include <vector>

// The two ways down (rides.json): astride a log in the flume's trough, from the great forest to the sawmill, and the zip line, from the mine's
// yard to the cove. Only downhill and with whatever one carries: they save the walk back, not the way up. CPU only.
namespace GB::Incremental
{
	struct FlumeRun;

	struct RideDef
	{
		float Hang = 0.0f, Eye = 1.7f, Ahead = 0.0f;                            // metres: the feet under the line, the eyes over the feet, the trolley before them
		float Start = 1.0f, Speed = 8.0f, Gather = 2.0f, Brake = 5.0f;          // metres a second (and a second a second)
		float Board = 0.7f, Leave = 0.7f;                                      // seconds
		float From = 0.0f, Short = 0.0f;                                       // metres of the line left out at its ends
		glm::vec2 Land{ 0.0f };                                                // world x, z
	};

	struct RidesDef
	{
		struct Post { glm::vec2 At{ 0.0f }; float Height = 3.0f; std::string Model; };   // world x, z; metres of the cable over its ground
		bool There = false;                    // the zip line's posts are the realistic look's (Look.h)
		RideDef Flume, Zip;
		std::string After;                     // the goal that opens the zip line
		std::map<std::string, int> Cost;
		std::vector<Post> Posts;
		float Sag = 0.02f;
		std::string Opened;
		std::string Load(const std::string& dir);
	};

	struct RideLine
	{
		std::vector<glm::vec3> Points;         // world metres, from its top to its foot
		float Length() const;
		glm::vec3 At(float s) const;
		glm::vec3 Dir(float s) const;          // unit, down the line
	};
	RideLine FlumeRideLine(const FlumeRun& run);
	// The cable from post to post over `ground` (world x, z -> height), each stretch hanging `Sag` of its length.
	RideLine ZipRideLine(const RidesDef& def, const std::function<float(float, float)>& ground);
	// The heading (degrees, as the look's decor) of post `i`: down the line.
	float PostYaw(const RidesDef& def, size_t i);

	// Who rides: gets on, goes and is left on foot at the landing. Nothing of it is saved (a game saved on the way is saved at the landing).
	class Ride
	{
	public:
		enum class Kind { None, Flume, Zip };
		enum class Phase { Board, Go, Leave };
		void Begin(Kind kind, const RideDef& def, const RideLine& line, const glm::vec3& feet, float landHeight);
		bool Step(float dt);                   // false: it is over, the rider on foot at Feet()
		void Cancel() { What = Kind::None; }
		bool On() const { return What != Kind::None; }
		glm::vec3 Feet() const;
		float Yaw() const;                     // radians: the way it goes, as the eyes' (0 looks to -z)
		float EyeHeight(float standing) const; // over the feet, from standing to the ride's and back
		float Share() const { return m_Line ? m_S / m_Line->Length() : 0.0f; }   // of the whole line

		Kind What = Kind::None;
		Phase Now = Phase::Board;
		float V = 0.0f;
		float S() const { return m_S; }

	private:
		const RideDef* m_Def = nullptr;        // the content's: they outlive the ride
		const RideLine* m_Line = nullptr;
		glm::vec3 m_From{ 0.0f }, m_To{ 0.0f };
		float m_S = 0.0f, m_Clock = 0.0f;
	};
}

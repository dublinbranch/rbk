#include "pretty_print.h"

#include <boost/json.hpp>

namespace {
namespace json = boost::json;

/** One serializer and one buffer for the whole print. json::serialize() per key and per number clears a
 *  4 KiB stack buffer each time (we build with -ftrivial-auto-var-init) and makes a std::string. */
struct Printer {
	std::string&     os;
	std::string&     indent;
	json::serializer sr;
	char             buf[512];

	Printer(std::string& _os, std::string& _indent)
	    : os(_os), indent(_indent) {
	}

	/** T = value (a number), string, or string_view (a key). */
	template <class T>
	void scalar(const T& item) {
		if constexpr (std::is_same_v<T, json::string_view>) {
			sr.reset(item);
		} else {
			sr.reset(&item);
		}
		while (!sr.done()) {
			const auto part = sr.read(buf, sizeof(buf));
			os.append(part.data(), part.size());
		}
	}

	void print(const json::object& obj) {
		os += "{\n";
		indent.append(4, ' ');
		bool first = true;
		for (const auto& item : obj) {
			if (!first) {
				os += ",\n";
			}
			first = false;
			os += indent;
			scalar(json::string_view(item.key()));
			os += " : ";
			print(item.value());
		}
		close('}');
	}

	void print(const json::array& arr) {
		os += "[\n";
		indent.append(4, ' ');
		bool first = true;
		for (const auto& item : arr) {
			if (!first) {
				os += ",\n";
			}
			first = false;
			os += indent;
			print(item);
		}
		close(']');
	}

	void close(char bracket) {
		os += "\n";
		indent.resize(indent.size() - 4);
		os += indent;
		os += bracket;
	}

	void print(const json::value& jv) {
		switch (jv.kind()) {
		case json::kind::object:
			return print(jv.get_object());
		case json::kind::array:
			return print(jv.get_array());
		case json::kind::string:
			return scalar(jv.get_string());
		case json::kind::uint64:
		case json::kind::int64:
		case json::kind::double_:
			return scalar(jv);
		case json::kind::bool_:
			os += jv.get_bool() ? "true" : "false";
			return;
		case json::kind::null:
			os += "null";
			return;
		}
	}
};

template <class T>
void printAll(std::string& os, const T& item, std::string* indent) {
	std::string none;
	if (!indent) {
		indent = &none;
	}
	Printer(os, *indent).print(item);
	if (indent->empty()) {
		os += "\n";
	}
}
} // namespace

void pretty_print(std::string& os, boost::json::value const& jv, std::string* indent) {
	printAll(os, jv, indent);
}

std::string pretty_print(const boost::json::value& jv) {
	std::string res;
	printAll(res, jv, nullptr);
	return res;
}

std::string pretty_printPlain(const boost::json::object& obj) {
	std::string res;
	printAll(res, obj, nullptr);
	return res;
}

std::string pretty_printPlain(const boost::json::array& arr) {
	std::string res;
	printAll(res, arr, nullptr);
	return res;
}

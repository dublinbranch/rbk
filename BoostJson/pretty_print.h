#pragma once

// Standalone: Boost.JSON + std only. Do not pull extra.h (Qt, mysql, fmt wrappers).
#include <boost/json/value.hpp>
#include <concepts>
#include <string>

void        pretty_print(std::string& os, boost::json::value const& jv, std::string* indent = nullptr);
std::string pretty_print(boost::json::value const& jv);
/** An object or an array as it is: the overload above first copies it into a value. */
std::string pretty_printPlain(boost::json::object const& obj);
std::string pretty_printPlain(boost::json::array const& arr);

/** A template, so that pretty_print({...}) still means the value and is not ambiguous. */
template <class T>
    requires std::same_as<T, boost::json::object> || std::same_as<T, boost::json::array>
std::string pretty_print(T const& item) {
	return pretty_printPlain(item);
}

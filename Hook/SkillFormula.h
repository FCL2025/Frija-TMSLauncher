#pragma once
#include <functional>
#include <string>

// The formulas that newer clients have in "common" instead of numbers for every level, such as 10+2*x
namespace SkillFormula {
	// x is the level, u() rounds up and d() down. False if it is no formula
	bool Calculate(const wchar_t* sFormula, int nLevel, int& nResult);
	// Up to 100% in newer clients. The old ones calculate 5 * mastery + 10
	long ToOldMastery(long nMastery);
	// Replaces the names behind # in a description, such as #damage. getValue returns false for an unknown name
	std::wstring Describe(const std::wstring& sText, const std::function<bool(const std::wstring& sName, std::wstring& sValue)>& getValue);
}

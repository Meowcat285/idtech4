# Runs in the source directory of OpenAL Soft after it was downloaded, see Dependencies.cmake.
#
# Visual Studio 2026 can't use a pointer to std::unique_ptr's operator* here, so use a lambda.
# This can go when a newer version of OpenAL Soft builds without it.

set(old "std::views::transform(&ContextBase::EffectSlotCluster::operator*)")
set(new "std::views::transform([](ContextBase::EffectSlotCluster const &cluster) -> auto& { return *cluster; })")

file(READ alc/alc.cpp source)
string(FIND "${source}" "${old}" old_position)
string(FIND "${source}" "${new}" new_position)
if(NOT old_position EQUAL -1)
	string(REPLACE "${old}" "${new}" source "${source}")
	file(WRITE alc/alc.cpp "${source}")
elseif(new_position EQUAL -1)
	message(FATAL_ERROR "The code that this should change isn't in alc/alc.cpp. Is it still needed for this version?")
endif()

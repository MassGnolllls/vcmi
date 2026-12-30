set(claudeAI_SRCS
		FairAI.cpp
		Status.cpp
		Perception/Perception.cpp
		Combat/CombatSim.cpp
		Combat/GuardModel.cpp
		Combat/SpellSim.cpp
		Combat/FairBattleAI.cpp
		Combat/Puppet.cpp
		Adventure/AdventureAI.cpp
		Adventure/Itinerary.cpp
		Adventure/TownPlan.cpp
)

# Components of VCMI's BattleAI reused by the combat module (hero spells, special units,
# engine-based enumeration of legal attacks). Compiled into ClaudeAI so the libraries stay independent.
set(battleAIDir ${CMAKE_CURRENT_SOURCE_DIR}/../BattleAI)
list(APPEND claudeAI_SRCS
		${battleAIDir}/AttackPossibility.cpp
		${battleAIDir}/BattleAI.cpp
		${battleAIDir}/BattleEvaluator.cpp
		${battleAIDir}/BattleExchangeVariant.cpp
		${battleAIDir}/EnemyInfo.cpp
		${battleAIDir}/PossibleSpellcast.cpp
		${battleAIDir}/PotentialTargets.cpp
		${battleAIDir}/SpellTargetsEvaluator.cpp
		${battleAIDir}/StackWithBonuses.cpp
		${battleAIDir}/ThreatMap.cpp
)

set(claudeAI_HEADERS
		StdInc.h

		FairAI.h
		Status.h
		Perception/Perception.h
		Combat/CombatSim.h
		Combat/GuardModel.h
		Combat/HexTables.h
		Combat/SpellSim.h
		Combat/FairBattleAI.h
		Combat/Puppet.h
		Adventure/AdventureAI.h
		Adventure/BuildPlan.h
		Adventure/Itinerary.h
		Adventure/GoblinPlan.h
		Adventure/GoblinWeights.h
		Adventure/Deployment.h
		Adventure/DeploymentWeights.h
		Adventure/Params.h
)

if(NOT ENABLE_STATIC_LIBS)
	list(APPEND claudeAI_SRCS main.cpp StdInc.cpp)
endif()
assign_source_group(${claudeAI_SRCS} ${claudeAI_HEADERS})

if(ENABLE_STATIC_LIBS)
	add_library(ClaudeAI STATIC ${claudeAI_SRCS} ${claudeAI_HEADERS})
else()
	add_library(ClaudeAI SHARED ${claudeAI_SRCS} ${claudeAI_HEADERS})
	install(TARGETS ClaudeAI RUNTIME DESTINATION ${AI_LIB_DIR} LIBRARY DESTINATION ${AI_LIB_DIR})
endif()

# The play profile is a readable file (config/ai/claudeai/profile.json); a copy is built into the
# library for installations that lack the file.
file(READ ${CMAKE_SOURCE_DIR}/config/ai/claudeai/profile.json CAI_PROFILE_CONTENT)
configure_file(ProfileDefault.h.in ${CMAKE_CURRENT_BINARY_DIR}/ProfileDefault.h @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/config/ai/claudeai/profile.json)

target_include_directories(ClaudeAI PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(ClaudeAI PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ClaudeAI PRIVATE vcmi TBB::tbb)
if(WIN32)
	# the test bench's remote control of battles (Combat/Puppet.cpp) talks over a socket of this machine
	target_link_libraries(ClaudeAI PRIVATE ws2_32 mswsock)
endif()

vcmi_set_output_dir(ClaudeAI "AI")
enable_pch(ClaudeAI)

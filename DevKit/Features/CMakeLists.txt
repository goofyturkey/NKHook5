target_sources(DevKit PRIVATE
	"CreateMod.cpp"
	"Feature.cpp"
	"Package.cpp"
	"PackSprite.cpp"
	"RunMerge.cpp"
    "Setup.cpp"
	"SplitSprite.cpp"
	"Test.cpp"
    "UpdateMod.cpp"
)

# This feature launches a Windows executable and is not registered on Android.
if(WIN32)
    target_sources(DevKit PRIVATE "RunMod.cpp")
endif()

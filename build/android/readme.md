# USEFUL ADB COMMANDS

## VERSION
`version.properties` is the release F-Droid reads (#3082); keep it equal to the
tag — `bin/release/check-android-version.sh` checks it in the release workflow.
In fdroiddata: `UpdateCheckData: build/android/version.properties|versionCode=(\d+)|.|versionName=(\S+)`.

## BUILD IN DOCKER

You may need to add exec `sdkmanager "ndk;23.2.8568313"` just before `./gradlew assembleRelease`, the version must match the one shown in `app/build.gradle`.

```
winpty docker exec -it nice_goldwasser bash -c "cd /tic80/build/android && ./gradlew assembleRelease" && adb install -r app/build/outputs/apk/arm8/release/app-arm8-release.apk && adb shell am start -n io.github.pessoa736.ticotico/com.nesbox.tic.TIC
```

## INSTALL APP AND RUN
```
release: adb install -r app/build/outputs/apk/arm8/release/app-arm8-release.apk && adb shell am start -n io.github.pessoa736.ticotico/com.nesbox.tic.TIC

debug: adb install -r app/build/outputs/apk/arm8/debug/app-arm8-debug.apk && adb shell am start -n io.github.pessoa736.ticotico/com.nesbox.tic.TIC
```

## VIEW APP LOG
```
adb logcat --pid `adb shell pidof io.github.pessoa736.ticotico`
```

## STOP APP
```
adb shell am force-stop io.github.pessoa736.ticotico
```

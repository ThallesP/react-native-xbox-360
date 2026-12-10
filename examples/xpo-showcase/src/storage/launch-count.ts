import { AsyncStorage } from "xpo-storage";

async function recordLaunch() {
  const previousCount = Number(await AsyncStorage.getItem("launchCount"));
  await AsyncStorage.setItem("launchCount", String(previousCount + 1));
  return previousCount + 1;
}

export const launchCount = recordLaunch();

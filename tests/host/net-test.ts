import "../../packages/react-native/src/net/install-net";
import { runNetChecks, type NetCheckTarget } from "../net/net-checks";

declare const __test: { finish(code: number): void };
declare const __netTestTarget: NetCheckTarget;

runNetChecks(__netTestTarget, (line) => console.log(line)).then(
  (failures) => __test.finish(failures ? 1 : 0),
  (error: Error) => {
    console.log(`FAIL crashed ${error.message}\n${error.stack}`);
    __test.finish(1);
  },
);

import { useSafeAreaInsets } from "../safe-area";
import { View, type ViewProps } from "./view";

export function SafeAreaView({ style, ...props }: ViewProps) {
  const insets = useSafeAreaInsets();
  return <View {...props} style={[style, { paddingTop: insets.top, paddingRight: insets.right, paddingBottom: insets.bottom, paddingLeft: insets.left }]} />;
}

import type { NativeEvent } from "./events";
import type { EventName } from "./prop-names";

export const HANDLER_PROP: Record<EventName, string> = {
  press: "onPress",
  pressIn: "onPressIn",
  pressOut: "onPressOut",
  longPress: "onLongPress",
  focus: "onFocus",
  blur: "onBlur",
  layout: "onLayout",
  scroll: "onScroll",
  changeText: "onChangeText",
  submitEditing: "onSubmitEditing",
};

function pressEvent({ target }: NativeEvent) {
  return { nativeEvent: { target }, target };
}

export const toReactEvent: Record<EventName, (event: NativeEvent) => unknown> = {
  press: pressEvent,
  pressIn: pressEvent,
  pressOut: pressEvent,
  longPress: pressEvent,
  focus: pressEvent,
  blur: pressEvent,
  layout: ({ values: [x, y, width, height] }) => ({ nativeEvent: { layout: { x, y, width, height } } }),
  scroll: ({ values: [x, y, contentWidth, contentHeight, width, height] }) => ({
    nativeEvent: {
      contentOffset: { x, y },
      contentSize: { width: contentWidth, height: contentHeight },
      layoutMeasurement: { width, height },
    },
  }),
  changeText: ({ text }) => text,
  submitEditing: ({ text }) => ({ nativeEvent: { text } }),
};

import { Fragment, type ComponentType, type ReactElement, type Ref } from "react";
import type { NativeMethods } from "../native-methods";
import { ScrollView, type ScrollViewProps } from "./scroll-view";

export type ListRenderItemInfo<T> = { item: T; index: number };

export type FlatListProps<T> = Omit<ScrollViewProps, "children" | "ref"> & {
  ref?: Ref<NativeMethods>;
  data: readonly T[];
  renderItem: (info: ListRenderItemInfo<T>) => ReactElement | null;
  keyExtractor?: (item: T, index: number) => string;
  ItemSeparatorComponent?: ComponentType;
  ListHeaderComponent?: ComponentType | ReactElement;
  ListFooterComponent?: ComponentType | ReactElement;
  ListEmptyComponent?: ComponentType | ReactElement;
  inverted?: boolean;
};

function renderSlot(Slot: ComponentType | ReactElement | undefined) {
  if (!Slot) return null;
  if (typeof Slot === "function") return <Slot />;
  return Slot;
}

export function FlatList<T>({
  data,
  renderItem,
  keyExtractor = (_item, index) => String(index),
  ItemSeparatorComponent,
  ListHeaderComponent,
  ListFooterComponent,
  ListEmptyComponent,
  inverted = false,
  contentContainerStyle,
  ...props
}: FlatListProps<T>) {
  const items = data.map((item, index) => (
    <Fragment key={keyExtractor(item, index)}>
      {index > 0 && ItemSeparatorComponent ? <ItemSeparatorComponent /> : null}
      {renderItem({ item, index })}
    </Fragment>
  ));
  const isEmpty = data.length === 0;
  const direction = inverted ? { flexDirection: props.horizontal ? ("row-reverse" as const) : ("column-reverse" as const) } : null;
  return (
    <ScrollView {...props} contentContainerStyle={[direction, contentContainerStyle]}>
      {renderSlot(ListHeaderComponent)}
      {isEmpty ? renderSlot(ListEmptyComponent) : items}
      {renderSlot(ListFooterComponent)}
    </ScrollView>
  );
}

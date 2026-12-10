import { PROP_NAMES, VIEW_TYPES } from "../src/prop-names";
import type { NativeUI } from "../src/native";

export type FakeNode = { tag: number; type: string; props: Record<string, unknown>; text: string; children: FakeNode[] };

export function installFakeNativeUI() {
  const nodes = new Map<number, FakeNode>();
  const log: string[] = [];
  let root = 0;
  const fake: NativeUI = {
    create(tag, type) {
      nodes.set(tag, { tag, type: VIEW_TYPES[type], props: {}, text: "", children: [] });
    },
    setProps(tag, props) {
      const node = nodes.get(tag);
      for (let index = 0; index < props.length; index += 2) {
        const name = PROP_NAMES[Number(props[index])];
        if (node) node.props[name] = props[index + 1];
      }
      log.push(`props ${tag} ${JSON.stringify(props)}`);
    },
    setText(tag, text) {
      const node = nodes.get(tag);
      if (node) node.text = text;
    },
    insert(parentTag, childTag, beforeTag) {
      const parent = nodes.get(parentTag);
      const child = nodes.get(childTag);
      if (!parent || !child) throw new Error(`insert ${parentTag} ${childTag}`);
      parent.children = parent.children.filter((existing) => existing !== child);
      const at = beforeTag ? parent.children.findIndex((existing) => existing.tag === beforeTag) : -1;
      if (at < 0) parent.children.push(child);
      else parent.children.splice(at, 0, child);
    },
    remove(parentTag, childTag) {
      const parent = nodes.get(parentTag);
      if (parent) parent.children = parent.children.filter((existing) => existing.tag !== childTag);
    },
    setRoot(tag) {
      root = tag;
    },
    commit() {
      log.push("commit");
    },
    measure: () => [0, 0, 100, 20, 0, 0],
    focus() {},
    scrollTo() {},
    showKeyboard() {},
  };
  globalThis.__rnxUI = fake;
  const describe = (node: FakeNode): string => {
    if (node.type === "RawText") return JSON.stringify(node.text);
    const props = Object.entries(node.props).map(([key, value]) => `${key}=${value}`).join(" ");
    return `<${node.type}${props ? " " + props : ""}>${node.children.map(describe).join("")}</${node.type}>`;
  };
  return { log, tree: () => describe(nodes.get(root) as FakeNode), nodes };
}

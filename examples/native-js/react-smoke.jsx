import { memo, useEffect, useLayoutEffect, useReducer, useState } from "react";
import { hostTree, render } from "./tree-renderer";

const ROW_COUNT = 160;
const SELECT_COUNT = 16;
const actions = [...Array(SELECT_COUNT).fill("select"), "retheme", "reverse", "halve"];

const reducers = {
  select: (state) => ({ ...state, selected: (state.selected + 7) % ROW_COUNT }),
  retheme: (state) => ({ ...state, theme: "dark" }),
  reverse: (state) => ({ ...state, order: state.order.toReversed() }),
  halve: (state) => ({ ...state, order: state.order.filter((index) => index % 2 === 0) }),
};

const Row = memo(function Row({ index, selectedAtTick, theme }) {
  const isSelected = selectedAtTick !== undefined;
  return (
    <row index={index} selected={isSelected} theme={theme}>
      <label>{`Item ${index}`}</label>
      <badge tone={isSelected ? "accent" : "muted"}>{isSelected ? `tick ${selectedAtTick}` : "idle"}</badge>
    </row>
  );
});

function Clock() {
  const [ticks, setTicks] = useState(0);
  useEffect(() => {
    const interval = setInterval(() => setTicks((current) => current + 1), 10);
    return () => clearInterval(interval);
  }, []);
  return <clock>{ticks}</clock>;
}

function App({ onCommit }) {
  const [state, dispatch] = useReducer((current, action) => ({ ...reducers[action](current), tick: current.tick + 1 }), {
    tick: 0,
    selected: 0,
    theme: "light",
    order: Array.from({ length: ROW_COUNT }, (unused, index) => index),
  });
  useLayoutEffect(() => {
    onCommit(state.tick, dispatch);
  }, [state.tick]);
  return (
    <screen title="react smoke">
      <Clock />
      <list>
        {state.order.map((index) => (
          <Row key={index} index={index} selectedAtTick={index === state.selected ? state.tick : undefined} theme={state.theme} />
        ))}
      </list>
    </screen>
  );
}

function countNodes(node) {
  return 1 + node.children.reduce((total, child) => total + countNodes(child), 0);
}

function findAll(node, type) {
  return [...(node.type === type ? [node] : []), ...node.children.flatMap((child) => findAll(child, type))];
}

function textOf(node) {
  return node.type === "#text" ? node.text : node.children.map(textOf).join("");
}

function report(name, isOk) {
  console.log(`${isOk ? "PASS" : "FAIL"} ${name}`);
}

const root = hostTree();
const durationsMs = [];
let renderStartedMs = performance.now();

function onCommit(tick, dispatch) {
  const durationMs = performance.now() - renderStartedMs;
  if (tick === 0) {
    const rows = findAll(root, "row");
    console.log(`REACT first render ${durationMs.toFixed(1)} ms, ${countNodes(root) - 1} host nodes, ${rows.length} rows`);
    report("react first render tree", rows.length === ROW_COUNT && textOf(rows[0]) === "Item 0tick 0" && textOf(rows[1]) === "Item 1idle");
  } else {
    durationsMs.push(durationMs);
  }
  if (tick === actions.length) return setTimeout(finish, 30);
  setTimeout(() => {
    renderStartedMs = performance.now();
    dispatch(actions[tick]);
  }, 0);
}

function finish() {
  const rows = findAll(root, "row");
  const selectedRows = rows.filter((row) => row.props.selected);
  const selectsMs = durationsMs.slice(0, SELECT_COUNT);
  const [rethemeMs, reverseMs, halveMs] = durationsMs.slice(SELECT_COUNT);
  const averageMs = selectsMs.reduce((total, duration) => total + duration, 0) / SELECT_COUNT;
  console.log(`REACT update ${averageMs.toFixed(1)} ms avg, ${Math.max(...selectsMs).toFixed(1)} ms max over ${SELECT_COUNT} state updates that change 2 rows`);
  console.log(`REACT update all ${ROW_COUNT} rows ${rethemeMs.toFixed(1)} ms, reverse ${ROW_COUNT} keyed rows ${reverseMs.toFixed(1)} ms, remove ${ROW_COUNT / 2} rows ${halveMs.toFixed(1)} ms`);
  console.log(`REACT final tree ${countNodes(root) - 1} host nodes, ${rows.length} rows, clock ${textOf(findAll(root, "clock")[0])}`);
  report(
    "react updates tree",
    rows.length === ROW_COUNT / 2 &&
      rows[0].props.index === ROW_COUNT - 2 &&
      rows.every((row) => row.props.theme === "dark") &&
      selectedRows.length === 1 &&
      selectedRows[0].props.index === (SELECT_COUNT * 7) % ROW_COUNT &&
      textOf(selectedRows[0]) === `Item ${selectedRows[0].props.index}tick ${actions.length}`,
  );
  report("react effects and intervals", Number(textOf(findAll(root, "clock")[0])) > 0);
  render(null, root);
  setTimeout(() => report("react unmount", root.children.length === 0), 30);
}

render(<App onCommit={onCommit} />, root);

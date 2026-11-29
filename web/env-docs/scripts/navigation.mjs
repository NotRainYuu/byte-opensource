export function navigationPages(node) {
  if(typeof node==='string')return [node];
  if(Array.isArray(node))return node.flatMap(navigationPages);
  if(!node||typeof node!=='object')return [];
  return [...new Set(Object.entries(node).flatMap(([key,value])=>
    ['pages','groups','tabs','anchors','dropdowns','languages','versions'].includes(key)?navigationPages(value):key==='root'?[value]:[]))];
}

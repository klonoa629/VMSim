<script setup lang="ts">
import { BarChart } from 'echarts/charts'
import type { BarSeriesOption } from 'echarts/charts'
import { GridComponent, TooltipComponent } from 'echarts/components'
import type { GridComponentOption, TooltipComponentOption } from 'echarts/components'
import { init, use } from 'echarts/core'
import type { ComposeOption, EChartsType } from 'echarts/core'
import { SVGRenderer } from 'echarts/renderers'
import { onBeforeUnmount, onMounted, ref, watch } from 'vue'
import type { ExperimentGroup } from '../utils/tlb-experiment'

const props = defineProps<{ groups: ExperimentGroup[] }>()
const container = ref<HTMLDivElement | null>(null)
let chart: EChartsType | undefined
let observer: ResizeObserver | undefined

use([BarChart, GridComponent, TooltipComponent, SVGRenderer])
type ChartOption = ComposeOption<BarSeriesOption | GridComponentOption | TooltipComponentOption>

function renderChart() {
  const option: ChartOption = {
    animation: false,
    color: ['#82e2e5', '#f2c184'],
    grid: { left: 52, right: 48, top: 32, bottom: 32 },
    tooltip: { trigger: 'axis', confine: true, axisPointer: { type: 'shadow' } },
    xAxis: {
      type: 'category',
      data: props.groups.map(({ name }) => name + ' 组'),
      axisLabel: { color: '#e8eff4' },
      axisLine: { lineStyle: { color: '#2a3845' } },
    },
    yAxis: [
      {
        type: 'value',
        name: '%',
        min: 0,
        max: 100,
        axisLabel: { color: '#82e2e5' },
        nameTextStyle: { color: '#82e2e5' },
        splitLine: { lineStyle: { color: '#2a3845' } },
      },
      {
        type: 'value',
        name: 'ns',
        min: 0,
        axisLabel: { color: '#f2c184' },
        nameTextStyle: { color: '#f2c184' },
        splitLine: { show: false },
      },
    ],
    series: [
      {
        name: '平均命中率',
        type: 'bar',
        barMaxWidth: 52,
        data: props.groups.map(({ meanHitRate }) => Number((meanHitRate * 100).toFixed(2))),
        tooltip: { valueFormatter: (value) => value + '%' },
      },
      {
        name: '平均 EAT',
        type: 'bar',
        yAxisIndex: 1,
        barMaxWidth: 52,
        data: props.groups.map(({ meanEat }) => Number(meanEat.toFixed(2))),
        tooltip: { valueFormatter: (value) => value + ' ns' },
      },
    ],
  }
  chart?.setOption(option)
}

onMounted(() => {
  if (container.value === null) return
  chart = init(container.value, null, { renderer: 'svg' })
  renderChart()
  observer = new ResizeObserver(() => chart?.resize())
  observer.observe(container.value)
})

watch(() => props.groups, renderChart)
onBeforeUnmount(() => {
  observer?.disconnect()
  chart?.dispose()
})
</script>

<template>
  <figure class="chart-figure" aria-hidden="true">
    <figcaption>
      <span>平均命中率</span>
      <span>平均 EAT</span>
    </figcaption>
    <div ref="container" class="chart"></div>
  </figure>
</template>

<style scoped>
.chart-figure {
  min-width: 0;
  margin: 0;
}

figcaption {
  display: flex;
  flex-wrap: wrap;
  gap: 12px;
  color: var(--vm-cyan);
  font-size: 13px;
}

figcaption span + span {
  color: var(--vm-amber);
}

.chart {
  width: 100%;
  min-width: 0;
  height: 240px;
  overflow: hidden;
}
</style>

use crate::reference::{vector_add_reference, vector_mul_reference};
use crate::response::{parse_response, SimulatorResponse, WorkloadKind, WorkloadResult};
use crate::simulator::run_simulator;
use serde_json::json;
use std::fmt;
use std::path::Path;

const WARP_SIZE: usize = 32;
const CASE_LENGTHS: [usize; 5] = [1, 7, WARP_SIZE, WARP_SIZE + 5, WARP_SIZE * 2 + 1];
const SHARED_INPUT_LENGTHS: [usize; 2] = [37, 1_003];

#[derive(Debug)]
pub struct VectorValidationError(String);

impl fmt::Display for VectorValidationError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for VectorValidationError {}

fn deterministic_inputs(length: usize) -> (Vec<u32>, Vec<u32>) {
    let a = (0..length)
        .map(|index| match index % 4 {
            0 => u32::MAX,
            1 => u32::MAX - 1,
            _ => (index as u32).wrapping_mul(17),
        })
        .collect();
    let b = (0..length)
        .map(|index| match index % 4 {
            0 => 1,
            1 => 3,
            _ => (index as u32).wrapping_add(11),
        })
        .collect();
    (a, b)
}

fn shared_inputs(length: usize) -> (Vec<u32>, Vec<u32>) {
    (0..length)
        .map(|i| {
            let i = i as u32;
            (
                i.wrapping_mul(17).wrapping_add(1),
                i.wrapping_mul(31).wrapping_add(3),
            )
        })
        .unzip()
}

fn validate_case(
    executable: &Path,
    workload_name: &str,
    expected_workload: WorkloadKind,
    length: usize,
    block_size: usize,
    a: &[u32],
    b: &[u32],
    expected: &[u32],
) -> Result<(), VectorValidationError> {
    let grid_x = length.div_ceil(block_size);
    let request = json!({
        "workload": workload_name,
        "launch": {
            "grid": {"x": grid_x, "y": 1, "z": 1},
            "block": {"x": block_size, "y": 1, "z": 1}
        },
        "dimensions": {"length": length},
        "inputs": {"a": a, "b": b}
    });
    let context =
        format!("{workload_name} (length {length}, grid {grid_x}x1x1, block {block_size}x1x1)");
    let output = run_simulator(executable, &request.to_string())
        .map_err(|error| VectorValidationError(format!("{context}: {error}")))?;
    let response = parse_response(&output).map_err(|error| {
        let stderr = output.stderr.trim();
        let diagnostic = if stderr.is_empty() {
            String::new()
        } else {
            format!("; stderr: {stderr}")
        };
        VectorValidationError(format!(
            "{context}: invalid simulator response: {error}{diagnostic}"
        ))
    })?;
    let success = match response {
        SimulatorResponse::Success(success) => success,
        SimulatorResponse::Error(error) => {
            return Err(VectorValidationError(format!(
                "{context}: simulator returned {:?}: {}",
                error.code, error.message
            )))
        }
    };
    if success.workload != expected_workload {
        return Err(VectorValidationError(format!(
            "{context}: response workload mismatch (expected {expected_workload:?}, got {:?})",
            success.workload
        )));
    }
    let actual = match success.result {
        WorkloadResult::Values(values) => values,
        WorkloadResult::BlockSums(_) => {
            return Err(VectorValidationError(format!(
                "{context}: expected result.values, got result.blockSums"
            )))
        }
    };
    if actual.len() != expected.len() {
        return Err(VectorValidationError(format!(
            "{context}: result length mismatch (expected {}, got {})",
            expected.len(),
            actual.len()
        )));
    }
    for (index, (&expected_value, &actual_value)) in expected.iter().zip(&actual).enumerate() {
        if actual_value != expected_value {
            return Err(VectorValidationError(format!(
                "{context}: mismatch at index {index}: expected {expected_value}, got {actual_value}"
            )));
        }
    }
    Ok(())
}

pub fn validate_vectors(executable: &Path) -> Result<usize, VectorValidationError> {
    let mut validated = 0;
    for length in CASE_LENGTHS {
        let (a, b) = deterministic_inputs(length);
        let add = vector_add_reference(&a, &b).map_err(|error| {
            VectorValidationError(format!(
                "vector_add (length {length}) reference failed: {error}"
            ))
        })?;
        validate_case(
            executable,
            "vector_add",
            WorkloadKind::VectorAdd,
            length,
            WARP_SIZE,
            &a,
            &b,
            &add,
        )?;
        validated += 1;

        let mul = vector_mul_reference(&a, &b).map_err(|error| {
            VectorValidationError(format!(
                "vector_mul (length {length}) reference failed: {error}"
            ))
        })?;
        validate_case(
            executable,
            "vector_mul",
            WorkloadKind::VectorMul,
            length,
            WARP_SIZE,
            &a,
            &b,
            &mul,
        )?;
        validated += 1;
    }
    Ok(validated)
}

pub fn validate_cuda_jsonl(executable: &Path, jsonl: &str) -> Result<usize, VectorValidationError> {
    let mut records = Vec::new();
    for (line, text) in jsonl.lines().enumerate() {
        if text.trim().is_empty() {
            continue;
        }
        let record: serde_json::Value = serde_json::from_str(text).map_err(|error| {
            VectorValidationError(format!("CUDA JSONL line {}: {error}", line + 1))
        })?;
        match record.get("workload").and_then(|value| value.as_str()) {
            Some("reduction") => continue,
            Some("vector_add") => records.push(record),
            Some(workload) => {
                return Err(VectorValidationError(format!(
                    "CUDA JSONL line {}: unexpected workload {workload:?}",
                    line + 1
                )))
            }
            None => {
                return Err(VectorValidationError(format!(
                    "CUDA JSONL line {}: missing string workload",
                    line + 1
                )))
            }
        }
    }
    if records.len() != SHARED_INPUT_LENGTHS.len() {
        return Err(VectorValidationError(format!(
            "CUDA vector_add: expected {} records, found {}",
            SHARED_INPUT_LENGTHS.len(),
            records.len()
        )));
    }
    for length in SHARED_INPUT_LENGTHS {
        let matches: Vec<_> = records
            .iter()
            .filter(|record| record["input_length"].as_u64() == Some(length as u64))
            .collect();
        if matches.len() != 1 {
            return Err(VectorValidationError(format!(
                "CUDA vector_add (length {length}, block 256): expected one result record, found {}",
                matches.len()
            )));
        }
        let record = matches[0];
        if record["block_size"].as_u64() != Some(256) {
            return Err(VectorValidationError(format!(
                "CUDA vector_add (length {length}): expected block_size 256, got {:?}",
                record["block_size"]
            )));
        }
        let (a, b) = shared_inputs(length);
        let expected = vector_add_reference(&a, &b).map_err(|error| {
            VectorValidationError(format!(
                "vector_add (length {length}) reference failed: {error}"
            ))
        })?;
        validate_case(
            executable,
            "vector_add",
            WorkloadKind::VectorAdd,
            length,
            256,
            &a,
            &b,
            &expected,
        )?;
        let actual = record["values"].as_array().ok_or_else(|| {
            VectorValidationError(format!(
                "CUDA vector_add (length {length}, block 256): missing values array"
            ))
        })?;
        if actual.len() != expected.len() {
            return Err(VectorValidationError(format!(
                "CUDA vector_add (length {length}, block 256): result length mismatch (expected {}, got {})",
                expected.len(),
                actual.len()
            )));
        }
        for (index, (&expected_value, actual_value)) in expected.iter().zip(actual).enumerate() {
            let actual_value = actual_value.as_u64().ok_or_else(|| {
                VectorValidationError(format!(
                    "CUDA vector_add (length {length}): invalid uint32 value at index {index}"
                ))
            })?;
            if actual_value != u64::from(expected_value) {
                return Err(VectorValidationError(format!(
                    "CUDA vector_add (length {length}, block 256): mismatch at index {index}: expected {expected_value}, got {actual_value}"
                )));
            }
        }
    }
    Ok(SHARED_INPUT_LENGTHS.len())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn vector_inputs_are_repeatable_and_case_count_is_stable() {
        assert_eq!(deterministic_inputs(37), deterministic_inputs(37));
        assert_eq!(CASE_LENGTHS.len() * 2, 10);
    }

    #[test]
    fn production_vectors_match_references_for_all_launch_sizes() {
        let executable = crate::simulator::simulator_executable_path();
        let count = validate_vectors(&executable).unwrap_or_else(|error| {
            panic!(
                "end-to-end validation using {} failed: {error}",
                executable.display()
            )
        });
        assert_eq!(count, CASE_LENGTHS.len() * 2);
    }

    #[test]
    fn phase_641_cuda_jsonl_fixture_matches_cpu_and_production() {
        let executable = crate::simulator::simulator_executable_path();
        let mut jsonl = Vec::new();
        for length in SHARED_INPUT_LENGTHS {
            let (a, b) = shared_inputs(length);
            let expected = vector_add_reference(&a, &b).expect("equal generated lengths");
            jsonl.push(
                json!({"workload":"vector_add", "input_length":length, "block_size":256, "values":expected})
                    .to_string(),
            );
        }
        assert_eq!(
            validate_cuda_jsonl(&executable, &jsonl.join("\n"))
                .unwrap_or_else(|error| panic!("shared-input comparison failed: {error}")),
            2
        );
    }
}

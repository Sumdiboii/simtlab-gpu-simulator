use crate::simulator::SimulatorOutput;
use serde_json::{Map, Value};
use std::fmt;

const EXIT_SUCCESS: i32 = 0;
const EXIT_INVALID_REQUEST: i32 = 2;
const EXIT_EXECUTION_ERROR: i32 = 3;

const COUNTER_FIELDS: [&str; 26] = [
    "instructionsExecuted",
    "laneExecutions",
    "availableLaneOpportunities",
    "simulatedCycles",
    "arithmeticInstructions",
    "comparisonInstructions",
    "memoryInstructions",
    "controlFlowInstructions",
    "synchronizationInstructions",
    "specialRegisterInstructions",
    "globalLoadInstructions",
    "globalStoreInstructions",
    "globalMemoryBytesRequested",
    "globalMemorySegmentTransactions",
    "globalMemoryDistinctRequestedBytes",
    "globalMemoryIdealSegmentTransactions",
    "sharedLoadInstructions",
    "sharedStoreInstructions",
    "sharedMemoryBankAccesses",
    "sharedMemoryBankRequests",
    "sharedMemoryBankConflicts",
    "sharedMemoryBankConflictRequests",
    "conditionalBranchInstructions",
    "uniformTakenBranches",
    "uniformNotTakenBranches",
    "divergentBranches",
];

const PERCENTAGE_FIELDS: [&str; 4] = [
    "warpActiveLaneUtilizationPercent",
    "globalMemoryCoalescingEfficiencyPercent",
    "sharedMemoryBankConflictRatePercent",
    "branchDivergenceRatePercent",
];

/// Supported SimtLab workloads under the 6.1 JSON CLI contract.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum WorkloadKind {
    VectorAdd,
    VectorMul,
    Reduction,
    MatrixMul,
}

impl WorkloadKind {
    fn from_str(value: &str) -> Option<Self> {
        match value {
            "vector_add" => Some(Self::VectorAdd),
            "vector_mul" => Some(Self::VectorMul),
            "reduction" => Some(Self::Reduction),
            "matrix_mul" => Some(Self::MatrixMul),
            _ => None,
        }
    }
}

/// Validated workload result payload.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum WorkloadResult {
    Values(Vec<u32>),
    BlockSums(Vec<u32>),
}

/// Validated simulator statistics matching `simtlab::PerformanceStats`.
#[derive(Debug, Clone, PartialEq)]
pub struct PerformanceStatistics {
    pub instructions_executed: u64,
    pub lane_executions: u64,
    pub available_lane_opportunities: u64,
    pub simulated_cycles: u64,
    pub arithmetic_instructions: u64,
    pub comparison_instructions: u64,
    pub memory_instructions: u64,
    pub control_flow_instructions: u64,
    pub synchronization_instructions: u64,
    pub special_register_instructions: u64,
    pub global_load_instructions: u64,
    pub global_store_instructions: u64,
    pub global_memory_bytes_requested: u64,
    pub global_memory_segment_transactions: u64,
    pub global_memory_distinct_requested_bytes: u64,
    pub global_memory_ideal_segment_transactions: u64,
    pub shared_load_instructions: u64,
    pub shared_store_instructions: u64,
    pub shared_memory_bank_accesses: u64,
    pub shared_memory_bank_requests: u64,
    pub shared_memory_bank_conflicts: u64,
    pub shared_memory_bank_conflict_requests: u64,
    pub conditional_branch_instructions: u64,
    pub uniform_taken_branches: u64,
    pub uniform_not_taken_branches: u64,
    pub divergent_branches: u64,
    pub warp_active_lane_utilization_percent: f64,
    pub global_memory_coalescing_efficiency_percent: f64,
    pub shared_memory_bank_conflict_rate_percent: f64,
    pub branch_divergence_rate_percent: f64,
}

/// Validated success response returned by `simtlab`.
#[derive(Debug, Clone, PartialEq)]
pub struct SuccessResponse {
    pub workload: WorkloadKind,
    pub result: WorkloadResult,
    pub statistics: PerformanceStatistics,
}

/// Documented error codes returned by `simtlab`.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ErrorCode {
    InvalidRequest,
    ExecutionError,
}

impl ErrorCode {
    fn from_str(value: &str) -> Option<Self> {
        match value {
            "invalid_request" => Some(Self::InvalidRequest),
            "execution_error" => Some(Self::ExecutionError),
            _ => None,
        }
    }

    fn expected_exit_code(self) -> i32 {
        match self {
            Self::InvalidRequest => EXIT_INVALID_REQUEST,
            Self::ExecutionError => EXIT_EXECUTION_ERROR,
        }
    }
}

/// Validated error response returned by `simtlab`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ErrorResponse {
    pub code: ErrorCode,
    pub message: String,
    pub field: Option<String>,
}

/// Validated top-level CLI JSON response.
#[derive(Debug, Clone, PartialEq)]
pub enum SimulatorResponse {
    Success(SuccessResponse),
    Error(ErrorResponse),
}

/// Errors produced when parsing or contract-validating a `SimulatorOutput`.
#[derive(Debug)]
pub enum ResponseError {
    MissingExitCode,
    EmptyStdout,
    InvalidJson(serde_json::Error),
    NonObjectRoot,
    MissingField {
        field: String,
    },
    InvalidFieldType {
        field: String,
        expected: &'static str,
    },
    InvalidValue {
        field: String,
        detail: String,
    },
    UnexpectedField {
        field: String,
    },
    ExitStatusMismatch {
        expected: i32,
        actual: i32,
        detail: &'static str,
    },
}

impl fmt::Display for ResponseError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::MissingExitCode => {
                write!(f, "simulator terminated without a normal exit code")
            }
            Self::EmptyStdout => write!(f, "simulator stdout was empty"),
            Self::InvalidJson(source) => {
                write!(
                    f,
                    "simulator stdout was not a single valid JSON document: {source}"
                )
            }
            Self::NonObjectRoot => write!(f, "top-level JSON response must be an object"),
            Self::MissingField { field } => write!(f, "missing required JSON field '{field}'"),
            Self::InvalidFieldType { field, expected } => {
                write!(f, "JSON field '{field}' must be {expected}")
            }
            Self::InvalidValue { field, detail } => {
                write!(f, "JSON field '{field}' has invalid value: {detail}")
            }
            Self::UnexpectedField { field } => {
                write!(f, "unexpected JSON field '{field}'")
            }
            Self::ExitStatusMismatch {
                expected,
                actual,
                detail,
            } => write!(
                f,
                "exit status mismatch ({detail}): expected {expected}, got {actual}"
            ),
        }
    }
}

impl std::error::Error for ResponseError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            Self::InvalidJson(source) => Some(source),
            _ => None,
        }
    }
}

/// Parses and structurally validates a captured `SimulatorOutput` against the
/// SimtLab 6.1 JSON CLI contract.
pub fn parse_response(output: &SimulatorOutput) -> Result<SimulatorResponse, ResponseError> {
    let exit_code = output.exit_code.ok_or(ResponseError::MissingExitCode)?;

    if output.stdout.trim().is_empty() {
        return Err(ResponseError::EmptyStdout);
    }

    let root: Value = serde_json::from_str(&output.stdout).map_err(ResponseError::InvalidJson)?;
    let obj = root.as_object().ok_or(ResponseError::NonObjectRoot)?;

    let ok_val = require_field(obj, "ok", "ok")?;
    let ok = ok_val
        .as_bool()
        .ok_or_else(|| ResponseError::InvalidFieldType {
            field: "ok".to_owned(),
            expected: "a boolean",
        })?;

    if ok {
        let success = parse_success_object(obj)?;
        if exit_code != EXIT_SUCCESS {
            return Err(ResponseError::ExitStatusMismatch {
                expected: EXIT_SUCCESS,
                actual: exit_code,
                detail: "success response requires exit code 0",
            });
        }
        Ok(SimulatorResponse::Success(success))
    } else {
        let error = parse_error_object(obj)?;
        let expected_exit = error.code.expected_exit_code();
        if exit_code != expected_exit {
            return Err(ResponseError::ExitStatusMismatch {
                expected: expected_exit,
                actual: exit_code,
                detail: match error.code {
                    ErrorCode::InvalidRequest => "invalid_request requires exit code 2",
                    ErrorCode::ExecutionError => "execution_error requires exit code 3",
                },
            });
        }
        Ok(SimulatorResponse::Error(error))
    }
}

fn require_field<'a>(
    obj: &'a Map<String, Value>,
    key: &str,
    path: &str,
) -> Result<&'a Value, ResponseError> {
    obj.get(key).ok_or_else(|| ResponseError::MissingField {
        field: path.to_owned(),
    })
}

fn require_object<'a>(
    obj: &'a Map<String, Value>,
    key: &str,
    path: &str,
) -> Result<&'a Map<String, Value>, ResponseError> {
    let val = require_field(obj, key, path)?;
    val.as_object()
        .ok_or_else(|| ResponseError::InvalidFieldType {
            field: path.to_owned(),
            expected: "an object",
        })
}

fn require_non_empty_string<'a>(
    obj: &'a Map<String, Value>,
    key: &str,
    path: &str,
) -> Result<&'a str, ResponseError> {
    let val = require_field(obj, key, path)?;
    let s = val
        .as_str()
        .ok_or_else(|| ResponseError::InvalidFieldType {
            field: path.to_owned(),
            expected: "a string",
        })?;
    if s.trim().is_empty() {
        return Err(ResponseError::InvalidValue {
            field: path.to_owned(),
            detail: "must be non-empty".to_owned(),
        });
    }
    Ok(s)
}

fn reject_unexpected_fields(
    obj: &Map<String, Value>,
    allowed: &[&str],
    prefix: &str,
) -> Result<(), ResponseError> {
    for key in obj.keys() {
        if !allowed.contains(&key.as_str()) {
            let field = if prefix.is_empty() {
                key.clone()
            } else {
                format!("{prefix}.{key}")
            };
            return Err(ResponseError::UnexpectedField { field });
        }
    }
    Ok(())
}

fn parse_u32_array(
    obj: &Map<String, Value>,
    key: &str,
    path: &str,
) -> Result<Vec<u32>, ResponseError> {
    let arr = require_field(obj, key, path)?.as_array().ok_or_else(|| {
        ResponseError::InvalidFieldType {
            field: path.to_owned(),
            expected: "an array",
        }
    })?;
    let mut values = Vec::with_capacity(arr.len());
    for (idx, elem) in arr.iter().enumerate() {
        let elem_path = format!("{path}[{idx}]");
        let raw = elem
            .as_u64()
            .ok_or_else(|| ResponseError::InvalidFieldType {
                field: elem_path.clone(),
                expected: "a non-negative integer",
            })?;
        let val = u32::try_from(raw).map_err(|_| ResponseError::InvalidValue {
            field: elem_path,
            detail: format!("{raw} exceeds uint32 range 0..=4294967295"),
        })?;
        values.push(val);
    }
    Ok(values)
}

fn parse_u64_counter(obj: &Map<String, Value>, key: &str) -> Result<u64, ResponseError> {
    let path = format!("statistics.{key}");
    let val = require_field(obj, key, &path)?;
    val.as_u64().ok_or_else(|| ResponseError::InvalidFieldType {
        field: path,
        expected: "a non-negative 64-bit integer",
    })
}

fn parse_percentage(obj: &Map<String, Value>, key: &str) -> Result<f64, ResponseError> {
    let path = format!("statistics.{key}");
    let val = require_field(obj, key, &path)?;
    let num = val
        .as_f64()
        .ok_or_else(|| ResponseError::InvalidFieldType {
            field: path.clone(),
            expected: "a JSON number",
        })?;
    if !num.is_finite() || !(0.0..=100.0).contains(&num) {
        return Err(ResponseError::InvalidValue {
            field: path,
            detail: format!("{num} must be finite and within [0, 100]"),
        });
    }
    Ok(num)
}

fn parse_statistics(obj: &Map<String, Value>) -> Result<PerformanceStatistics, ResponseError> {
    for key in obj.keys() {
        if !COUNTER_FIELDS.contains(&key.as_str()) && !PERCENTAGE_FIELDS.contains(&key.as_str()) {
            return Err(ResponseError::UnexpectedField {
                field: format!("statistics.{key}"),
            });
        }
    }

    Ok(PerformanceStatistics {
        instructions_executed: parse_u64_counter(obj, "instructionsExecuted")?,
        lane_executions: parse_u64_counter(obj, "laneExecutions")?,
        available_lane_opportunities: parse_u64_counter(obj, "availableLaneOpportunities")?,
        simulated_cycles: parse_u64_counter(obj, "simulatedCycles")?,
        arithmetic_instructions: parse_u64_counter(obj, "arithmeticInstructions")?,
        comparison_instructions: parse_u64_counter(obj, "comparisonInstructions")?,
        memory_instructions: parse_u64_counter(obj, "memoryInstructions")?,
        control_flow_instructions: parse_u64_counter(obj, "controlFlowInstructions")?,
        synchronization_instructions: parse_u64_counter(obj, "synchronizationInstructions")?,
        special_register_instructions: parse_u64_counter(obj, "specialRegisterInstructions")?,
        global_load_instructions: parse_u64_counter(obj, "globalLoadInstructions")?,
        global_store_instructions: parse_u64_counter(obj, "globalStoreInstructions")?,
        global_memory_bytes_requested: parse_u64_counter(obj, "globalMemoryBytesRequested")?,
        global_memory_segment_transactions: parse_u64_counter(
            obj,
            "globalMemorySegmentTransactions",
        )?,
        global_memory_distinct_requested_bytes: parse_u64_counter(
            obj,
            "globalMemoryDistinctRequestedBytes",
        )?,
        global_memory_ideal_segment_transactions: parse_u64_counter(
            obj,
            "globalMemoryIdealSegmentTransactions",
        )?,
        shared_load_instructions: parse_u64_counter(obj, "sharedLoadInstructions")?,
        shared_store_instructions: parse_u64_counter(obj, "sharedStoreInstructions")?,
        shared_memory_bank_accesses: parse_u64_counter(obj, "sharedMemoryBankAccesses")?,
        shared_memory_bank_requests: parse_u64_counter(obj, "sharedMemoryBankRequests")?,
        shared_memory_bank_conflicts: parse_u64_counter(obj, "sharedMemoryBankConflicts")?,
        shared_memory_bank_conflict_requests: parse_u64_counter(
            obj,
            "sharedMemoryBankConflictRequests",
        )?,
        conditional_branch_instructions: parse_u64_counter(obj, "conditionalBranchInstructions")?,
        uniform_taken_branches: parse_u64_counter(obj, "uniformTakenBranches")?,
        uniform_not_taken_branches: parse_u64_counter(obj, "uniformNotTakenBranches")?,
        divergent_branches: parse_u64_counter(obj, "divergentBranches")?,
        warp_active_lane_utilization_percent: parse_percentage(
            obj,
            "warpActiveLaneUtilizationPercent",
        )?,
        global_memory_coalescing_efficiency_percent: parse_percentage(
            obj,
            "globalMemoryCoalescingEfficiencyPercent",
        )?,
        shared_memory_bank_conflict_rate_percent: parse_percentage(
            obj,
            "sharedMemoryBankConflictRatePercent",
        )?,
        branch_divergence_rate_percent: parse_percentage(obj, "branchDivergenceRatePercent")?,
    })
}

fn parse_success_object(obj: &Map<String, Value>) -> Result<SuccessResponse, ResponseError> {
    reject_unexpected_fields(obj, &["ok", "workload", "result", "statistics"], "")?;

    let workload_str = require_non_empty_string(obj, "workload", "workload")?;
    let workload =
        WorkloadKind::from_str(workload_str).ok_or_else(|| ResponseError::InvalidValue {
            field: "workload".to_owned(),
            detail: format!("unknown workload '{workload_str}'"),
        })?;

    let result_obj = require_object(obj, "result", "result")?;
    let result = match workload {
        WorkloadKind::VectorAdd | WorkloadKind::VectorMul | WorkloadKind::MatrixMul => {
            reject_unexpected_fields(result_obj, &["values"], "result")?;
            WorkloadResult::Values(parse_u32_array(result_obj, "values", "result.values")?)
        }
        WorkloadKind::Reduction => {
            reject_unexpected_fields(result_obj, &["blockSums"], "result")?;
            WorkloadResult::BlockSums(parse_u32_array(
                result_obj,
                "blockSums",
                "result.blockSums",
            )?)
        }
    };

    let stats_obj = require_object(obj, "statistics", "statistics")?;
    let statistics = parse_statistics(stats_obj)?;

    Ok(SuccessResponse {
        workload,
        result,
        statistics,
    })
}

fn parse_error_object(obj: &Map<String, Value>) -> Result<ErrorResponse, ResponseError> {
    reject_unexpected_fields(obj, &["ok", "error"], "")?;

    let err_obj = require_object(obj, "error", "error")?;
    reject_unexpected_fields(err_obj, &["code", "message", "field"], "error")?;

    let code_str = require_non_empty_string(err_obj, "code", "error.code")?;
    let code = ErrorCode::from_str(code_str).ok_or_else(|| ResponseError::InvalidValue {
        field: "error.code".to_owned(),
        detail: format!("unknown error code '{code_str}'"),
    })?;

    let message = require_non_empty_string(err_obj, "message", "error.message")?.to_owned();

    let field = match err_obj.get("field") {
        None => None,
        Some(_) => Some(require_non_empty_string(err_obj, "field", "error.field")?.to_owned()),
    };

    Ok(ErrorResponse {
        code,
        message,
        field,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    fn output(exit_code: Option<i32>, stdout: &str) -> SimulatorOutput {
        SimulatorOutput {
            exit_code,
            stdout: stdout.to_owned(),
            stderr: String::new(),
        }
    }

    fn valid_statistics_value() -> Value {
        json!({
            "instructionsExecuted": 15,
            "laneExecutions": 30,
            "availableLaneOpportunities": 480,
            "simulatedCycles": 17,
            "arithmeticInstructions": 7,
            "comparisonInstructions": 1,
            "memoryInstructions": 3,
            "controlFlowInstructions": 1,
            "synchronizationInstructions": 0,
            "specialRegisterInstructions": 3,
            "globalLoadInstructions": 2,
            "globalStoreInstructions": 1,
            "globalMemoryBytesRequested": 24,
            "globalMemorySegmentTransactions": 3,
            "globalMemoryDistinctRequestedBytes": 24,
            "globalMemoryIdealSegmentTransactions": 3,
            "sharedLoadInstructions": 0,
            "sharedStoreInstructions": 0,
            "sharedMemoryBankAccesses": 0,
            "sharedMemoryBankRequests": 0,
            "sharedMemoryBankConflicts": 0,
            "sharedMemoryBankConflictRequests": 0,
            "conditionalBranchInstructions": 0,
            "uniformTakenBranches": 0,
            "uniformNotTakenBranches": 0,
            "divergentBranches": 0,
            "warpActiveLaneUtilizationPercent": 6.25,
            "globalMemoryCoalescingEfficiencyPercent": 100.0,
            "sharedMemoryBankConflictRatePercent": 0.0,
            "branchDivergenceRatePercent": 0.0
        })
    }

    fn valid_success_value(workload: &str, result: Value) -> Value {
        json!({
            "ok": true,
            "workload": workload,
            "result": result,
            "statistics": valid_statistics_value()
        })
    }

    #[test]
    fn parses_all_four_valid_success_workloads() {
        let cases = [
            (
                "vector_add",
                json!({"values": [0, 4294967295u64]}),
                WorkloadKind::VectorAdd,
                WorkloadResult::Values(vec![0, u32::MAX]),
            ),
            (
                "vector_mul",
                json!({"values": [3, 8]}),
                WorkloadKind::VectorMul,
                WorkloadResult::Values(vec![3, 8]),
            ),
            (
                "reduction",
                json!({"blockSums": [30, 70]}),
                WorkloadKind::Reduction,
                WorkloadResult::BlockSums(vec![30, 70]),
            ),
            (
                "matrix_mul",
                json!({"values": [21, 24, 27, 47, 54, 61]}),
                WorkloadKind::MatrixMul,
                WorkloadResult::Values(vec![21, 24, 27, 47, 54, 61]),
            ),
        ];

        for (name, result_json, expected_kind, expected_result) in cases {
            let stdout = format!("{}\n", valid_success_value(name, result_json));
            let parsed = parse_response(&output(Some(0), &stdout))
                .expect("valid success response should parse");
            match parsed {
                SimulatorResponse::Success(resp) => {
                    assert_eq!(resp.workload, expected_kind);
                    assert_eq!(resp.result, expected_result);
                    assert_eq!(resp.statistics.instructions_executed, 15);
                    assert_eq!(resp.statistics.simulated_cycles, 17);
                    assert_eq!(resp.statistics.warp_active_lane_utilization_percent, 6.25);
                    assert_eq!(
                        resp.statistics.global_memory_coalescing_efficiency_percent,
                        100.0
                    );
                }
                SimulatorResponse::Error(err) => panic!("unexpected error response: {err:?}"),
            }
        }
    }

    #[test]
    fn parses_valid_error_responses_with_and_without_field() {
        let invalid_req =
            r#"{"ok":false,"error":{"code":"invalid_request","message":"missing length"}}"#;
        assert_eq!(
            parse_response(&output(Some(2), invalid_req)).unwrap(),
            SimulatorResponse::Error(ErrorResponse {
                code: ErrorCode::InvalidRequest,
                message: "missing length".to_owned(),
                field: None,
            })
        );

        let invalid_with_field = r#"{"ok":false,"error":{"code":"invalid_request","message":"invalid positive dimension: length","field":"dimensions.length"}}"#;
        assert_eq!(
            parse_response(&output(Some(2), invalid_with_field)).unwrap(),
            SimulatorResponse::Error(ErrorResponse {
                code: ErrorCode::InvalidRequest,
                message: "invalid positive dimension: length".to_owned(),
                field: Some("dimensions.length".to_owned()),
            })
        );

        let exec_err = SimulatorOutput {
            exit_code: Some(3),
            stdout: r#"{"ok":false,"error":{"code":"execution_error","message":"combined matrix allocations exceed the global address space"}}"#
                .to_owned()
                + "\n",
            stderr: "combined matrix allocations exceed the global address space\n".to_owned(),
        };
        assert_eq!(
            parse_response(&exec_err).unwrap(),
            SimulatorResponse::Error(ErrorResponse {
                code: ErrorCode::ExecutionError,
                message: "combined matrix allocations exceed the global address space".to_owned(),
                field: None,
            })
        );
    }

    #[test]
    fn rejects_empty_malformed_trailing_and_non_object_stdout() {
        assert!(matches!(
            parse_response(&output(Some(0), "")),
            Err(ResponseError::EmptyStdout)
        ));
        assert!(matches!(
            parse_response(&output(Some(0), "  \n\t ")),
            Err(ResponseError::EmptyStdout)
        ));
        assert!(matches!(
            parse_response(&output(Some(0), "{\"ok\":")),
            Err(ResponseError::InvalidJson(_))
        ));

        let single = format!(
            "{}\n",
            valid_success_value("vector_add", json!({"values": [4]}))
        );
        assert!(matches!(
            parse_response(&output(Some(0), &format!("{single}{{}}"))),
            Err(ResponseError::InvalidJson(_))
        ));
        assert!(matches!(
            parse_response(&output(Some(0), &format!("banner\n{single}"))),
            Err(ResponseError::InvalidJson(_))
        ));
        assert!(matches!(
            parse_response(&output(Some(0), "[]")),
            Err(ResponseError::NonObjectRoot)
        ));
        assert!(matches!(
            parse_response(&output(Some(0), "true")),
            Err(ResponseError::NonObjectRoot)
        ));
    }

    #[test]
    fn rejects_missing_fields_and_unknown_identifiers() {
        let missing_ok = r#"{"workload":"vector_add","result":{"values":[1]}}"#;
        assert!(matches!(
            parse_response(&output(Some(0), missing_ok)),
            Err(ResponseError::MissingField { ref field }) if field == "ok"
        ));

        let missing_workload = json!({
            "ok": true,
            "result": {"values": [1]},
            "statistics": valid_statistics_value()
        });
        assert!(matches!(
            parse_response(&output(Some(0), &missing_workload.to_string())),
            Err(ResponseError::MissingField { ref field }) if field == "workload"
        ));

        let unknown_workload = valid_success_value("unknown_kernel", json!({"values": [1]}));
        assert!(matches!(
            parse_response(&output(Some(0), &unknown_workload.to_string())),
            Err(ResponseError::InvalidValue { ref field, .. }) if field == "workload"
        ));

        let missing_error_obj = r#"{"ok":false}"#;
        assert!(matches!(
            parse_response(&output(Some(2), missing_error_obj)),
            Err(ResponseError::MissingField { ref field }) if field == "error"
        ));

        let unknown_error_code =
            r#"{"ok":false,"error":{"code":"dispatch_unavailable","message":"not wired"}}"#;
        assert!(matches!(
            parse_response(&output(Some(2), unknown_error_code)),
            Err(ResponseError::InvalidValue { ref field, .. }) if field == "error.code"
        ));

        let empty_message = r#"{"ok":false,"error":{"code":"invalid_request","message":"  "}}"#;
        assert!(matches!(
            parse_response(&output(Some(2), empty_message)),
            Err(ResponseError::InvalidValue { ref field, .. }) if field == "error.message"
        ));

        let empty_optional_field =
            r#"{"ok":false,"error":{"code":"invalid_request","message":"bad","field":""}}"#;
        assert!(matches!(
            parse_response(&output(Some(2), empty_optional_field)),
            Err(ResponseError::InvalidValue { ref field, .. }) if field == "error.field"
        ));

        let bad_optional_field_type =
            r#"{"ok":false,"error":{"code":"invalid_request","message":"bad","field":42}}"#;
        assert!(matches!(
            parse_response(&output(Some(2), bad_optional_field_type)),
            Err(ResponseError::InvalidFieldType { ref field, .. }) if field == "error.field"
        ));
    }

    #[test]
    fn rejects_incorrect_result_shapes_and_element_types() {
        let reduction_with_values = valid_success_value("reduction", json!({"values": [3]}));
        assert!(matches!(
            parse_response(&output(Some(0), &reduction_with_values.to_string())),
            Err(ResponseError::UnexpectedField { ref field }) if field == "result.values"
        ));

        let vector_with_block_sums = valid_success_value("vector_add", json!({"blockSums": [3]}));
        assert!(matches!(
            parse_response(&output(Some(0), &vector_with_block_sums.to_string())),
            Err(ResponseError::UnexpectedField { ref field }) if field == "result.blockSums"
        ));

        let missing_values = valid_success_value("matrix_mul", json!({}));
        assert!(matches!(
            parse_response(&output(Some(0), &missing_values.to_string())),
            Err(ResponseError::MissingField { ref field }) if field == "result.values"
        ));

        for bad_values in [
            json!("not-an-array"),
            json!([-1]),
            json!([1.5]),
            json!([4294967296u64]),
        ] {
            let doc = valid_success_value("vector_add", json!({"values": bad_values}));
            let err = parse_response(&output(Some(0), &doc.to_string())).unwrap_err();
            assert!(matches!(
                err,
                ResponseError::InvalidFieldType { .. } | ResponseError::InvalidValue { .. }
            ));
        }
    }

    #[test]
    fn rejects_missing_invalid_or_out_of_range_statistics() {
        let mut missing_counter = valid_success_value("vector_add", json!({"values": [1]}));
        missing_counter["statistics"]
            .as_object_mut()
            .unwrap()
            .remove("simulatedCycles");
        assert!(matches!(
            parse_response(&output(Some(0), &missing_counter.to_string())),
            Err(ResponseError::MissingField { ref field }) if field == "statistics.simulatedCycles"
        ));

        let mut float_counter = valid_success_value("vector_add", json!({"values": [1]}));
        float_counter["statistics"]["instructionsExecuted"] = json!(15.5);
        assert!(matches!(
            parse_response(&output(Some(0), &float_counter.to_string())),
            Err(ResponseError::InvalidFieldType { ref field, .. })
                if field == "statistics.instructionsExecuted"
        ));

        let mut bad_pct_type = valid_success_value("vector_add", json!({"values": [1]}));
        bad_pct_type["statistics"]["branchDivergenceRatePercent"] = json!("0.0");
        assert!(matches!(
            parse_response(&output(Some(0), &bad_pct_type.to_string())),
            Err(ResponseError::InvalidFieldType { ref field, .. })
                if field == "statistics.branchDivergenceRatePercent"
        ));

        for out_of_range in [-0.1, 100.1] {
            let mut bad_pct = valid_success_value("vector_add", json!({"values": [1]}));
            bad_pct["statistics"]["warpActiveLaneUtilizationPercent"] = json!(out_of_range);
            assert!(matches!(
                parse_response(&output(Some(0), &bad_pct.to_string())),
                Err(ResponseError::InvalidValue { ref field, .. })
                    if field == "statistics.warpActiveLaneUtilizationPercent"
            ));
        }
    }

    #[test]
    fn rejects_exit_status_mismatches_and_missing_exit_code() {
        let success_stdout = valid_success_value("vector_add", json!({"values": [4]})).to_string();
        assert!(matches!(
            parse_response(&output(None, &success_stdout)),
            Err(ResponseError::MissingExitCode)
        ));
        assert!(matches!(
            parse_response(&output(Some(2), &success_stdout)),
            Err(ResponseError::ExitStatusMismatch {
                expected: 0,
                actual: 2,
                ..
            })
        ));

        let invalid_req = r#"{"ok":false,"error":{"code":"invalid_request","message":"bad"}}"#;
        assert!(matches!(
            parse_response(&output(Some(0), invalid_req)),
            Err(ResponseError::ExitStatusMismatch {
                expected: 2,
                actual: 0,
                ..
            })
        ));
        assert!(matches!(
            parse_response(&output(Some(3), invalid_req)),
            Err(ResponseError::ExitStatusMismatch {
                expected: 2,
                actual: 3,
                ..
            })
        ));

        let exec_err = r#"{"ok":false,"error":{"code":"execution_error","message":"failed"}}"#;
        assert!(matches!(
            parse_response(&output(Some(2), exec_err)),
            Err(ResponseError::ExitStatusMismatch {
                expected: 3,
                actual: 2,
                ..
            })
        ));
    }
}
